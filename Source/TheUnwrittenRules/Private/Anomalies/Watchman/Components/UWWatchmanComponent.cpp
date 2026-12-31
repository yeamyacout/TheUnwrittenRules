#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "AISystem.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

namespace UW::Watchman
{
	const FName StateKey(TEXT("State"));
	const FName TargetKey(TEXT("Target"));
	const FName SoundKey(TEXT("LastHeardLocation"));
	const FName StopKey(TEXT("PatrolLocation"));
	const FName WarnKey(TEXT("NeedsWarning"));
	const FName ExecuteKey(TEXT("CanExecute"));
	const FName ActingKey(TEXT("Acting"));
}

// 只在遗留警棍震动时启用逐帧更新。
UUWWatchmanComponent::UUWWatchmanComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

// 从受控角色取得巡夜人规则组件。
UUWWatchmanComponent* UUWWatchmanComponent::FindWatchman(const APawn* Pawn)
{
	return IsValid(Pawn) ? Pawn->FindComponentByClass<UUWWatchmanComponent>() : nullptr;
}

// 连接共享怪异、警棍与回声区事件。
void UUWWatchmanComponent::BeginPlay()
{
	Super::BeginPlay();
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	Definition = Body ? Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition) : nullptr;
	if (!Definition)
	{
		UE_LOG(LogTemp, Error, TEXT("%s requires a Watchman Definition."), *GetPathName());
		return;
	}
	Baton = Cast<UStaticMeshComponent>(Body->FindComponentByTag(UStaticMeshComponent::StaticClass(), TEXT("WatchmanBaton")));
	if (Body->HasAuthority())
	{
		// 多留一次视角采样的移动余量，避免刚进入可听范围时丢失落脚通知。
		if (Definition->FootstepAttenuation)
		{
			Body->AnomalyComponent->ProtectAnimationRange(Definition->FootstepAttenuation->Attenuation.GetMaxDimension() + 200.f);
		}
		Body->AnomalyComponent->OnAnomalyReady.AddUniqueDynamic(this, &ThisClass::RefreshMemory);
		Body->AnomalyComponent->OnAnomalyDeath.AddUniqueDynamic(this, &ThisClass::Died);
		Body->GetCapsuleComponent()->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnBodyHit);
		Body->OnActorEndOverlap.AddUniqueDynamic(this, &ThisClass::LeftZone);
		Body->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::ControllerChanged);
	}
}

// 离场时注销事件和计时器。
void UUWWatchmanComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
	if (auto* Body = GetOwner<AUWAnomalyCharacter>())
	{
		Body->AnomalyComponent->OnAnomalyReady.RemoveDynamic(this, &ThisClass::RefreshMemory);
		Body->AnomalyComponent->OnAnomalyDeath.RemoveDynamic(this, &ThisClass::Died);
		Body->GetCapsuleComponent()->OnComponentHit.RemoveDynamic(this, &ThisClass::OnBodyHit);
		Body->OnActorEndOverlap.RemoveDynamic(this, &ThisClass::LeftZone);
		Body->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::ControllerChanged);
	}
	Records.Reset();
	ContactTarget.Reset();
	Super::EndPlay(Reason);
}

// 获取当前控制器所使用的黑板。
UBlackboardComponent* UUWWatchmanComponent::Board() const
{
	auto* AI = Cast<AAIController>(GetOwner<APawn>()->GetController());
	return AI ? AI->GetBlackboardComponent() : nullptr;
}

// 失去控制器时中止未完成动作，避免接管后继承旧目标。
void UUWWatchmanComponent::ControllerChanged(APawn* Pawn, AController* Previous, AController* Current)
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!Previous)
	{
		return;
	}
	// 同一控制器重新使用同一黑板资产时，引擎会保留旧值；这里只清理本规则的键。
	auto* AI = Cast<AAIController>(Previous);
	auto* OldBoard = IsValid(AI) ? AI->GetBlackboardComponent() : nullptr;
	if (IsValid(OldBoard) && OldBoard->GetBlackboardAsset())
	{
		using namespace UW::Watchman;
		for (const FName& Key : { TargetKey, SoundKey, StopKey, WarnKey, ExecuteKey, ActingKey })
		{
			OldBoard->ClearValue(Key);
		}
		OldBoard->SetValueAsEnum(StateKey, static_cast<uint8>(EUWWatchmanState::Patrol));
	}
	if (Body->AnomalyComponent->IsAnomalyDead())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(ListenTimer);
	Records.Reset();
	ContactTarget.Reset();
	ImpactLocation.Reset();
	FocusTarget.Reset();
	State = EUWWatchmanState::Patrol;
	Body->AnomalyComponent->SetCriticalActivity(false);
	PatrolInterval = 0.f;
	if (Definition)
	{
		Body->GetCharacterMovement()->MaxWalkSpeed = Definition->PatrolSpeed;
	}
	if (bActing)
	{
		FGameplayTagContainer Actions;
		Actions.AddTag(UWGameplayTags::Ability::Anomaly::Watchman::Warn);
		Actions.AddTag(UWGameplayTags::Ability::Anomaly::Watchman::Execute);
		Body->Abilities->CancelAbilities(&Actions);
	}
}

// 为行为树选择巡逻点，无路线时留在原地倾听。
bool UUWWatchmanComponent::ChoosePatrolStop()
{
	auto* BB = Board();
	if (!BB || !Definition || State != EUWWatchmanState::Patrol)
	{
		return false;
	}
	FVector Stop;
	if (!IsValid(PatrolRoute) || !PatrolRoute->NextStop(Cursor, Stop))
	{
		StartListening();
		return false;
	}
	BB->SetValueAsVector(UW::Watchman::StopKey, Stop);
	return true;
}

// 到达巡逻点后停止移动，暂时扩大听觉范围。
void UUWWatchmanComponent::StartListening()
{
	if (Definition && State == EUWWatchmanState::Patrol && !bActing)
	{
		State = EUWWatchmanState::Listen;
		GetWorld()->GetTimerManager().SetTimer(ListenTimer, this, &ThisClass::RefreshMemory,
			FMath::FRandRange(Definition->ListenMin, Definition->ListenMax), false);
		RefreshMemory();
	}
}

// 行为树的寻路任务成功后才开始计时，行走时间不占用静听时间。
void UUWWatchmanComponent::ArriveAtImpact()
{
	if (State != EUWWatchmanState::Investigate || !ImpactLocation.IsSet()) return;
	// 落点调查取代旧的远处线索，保留警告和标记的剩余时间。
	for (auto& Pair : Records)
	{
		Pair.Value.LastLocation = FAISystem::InvalidLocation;
	}
	GetWorld()->GetTimerManager().SetTimer(ListenTimer, this, &ThisClass::AbandonImpact,
		FMath::FRandRange(Definition->ListenMin, Definition->ListenMax), false);
	RefreshMemory();
}

// 静听结束或无法到达时撤销声源，保留仍然有效的个人违规记录。
void UUWWatchmanComponent::AbandonImpact()
{
	if (!ImpactLocation.IsSet()) return;
	GetWorld()->GetTimerManager().ClearTimer(ListenTimer);
	ImpactLocation.Reset();
	RefreshMemory();
}

// 身体碰撞只授权本次挥棍，不把接触写进听觉违规记录。
void UUWWatchmanComponent::OnBodyHit(UPrimitiveComponent* HitComponent, AActor* Other,
	UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	auto* Player = Cast<AUWInvestigatorCharacter>(Other);
	if (!Player || OtherComponent != Player->GetCapsuleComponent()
		|| State == EUWWatchmanState::Execute || ContactTarget.IsValid()) return;

	auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!Body->AnomalyComponent->IsAnomalyReady() || !Board()
		|| !FUWAnomalyConflictResolver::IsValidTarget(Body, Player)
		|| !WithinReach(Player, Definition->SwingRadius)) return;

	ContactTarget = Player;
	ImpactLocation.Reset();
	GetWorld()->GetTimerManager().ClearTimer(ListenTimer);
	if (bActing)
	{
		// 打断敲棍，警告能力结束时会通过 FinishAction 重新选择目标。
		FGameplayTagContainer Warning(UWGameplayTags::Ability::Anomaly::Watchman::Warn);
		Body->Abilities->CancelAbilities(&Warning);
	}
	else
	{
		RefreshTargets(Player);
	}
}

// 物品只提供待调查的位置，直接声音才会进入违规记录。
void UUWWatchmanComponent::Hear(AActor* Source, const FVector& Location, float Loudness, FName NoiseTag)
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!Definition || !Body->HasAuthority() || !IsValid(Source) || Source == Body || Source->GetWorld() != GetWorld()
		|| Source->IsActorBeingDestroyed() || Location.ContainsNaN() || !FMath::IsFinite(Loudness))
	{
		return;
	}
	const bool bDead = Body->AnomalyComponent->IsAnomalyDead();
	const float Transmission = UUWNoiseLibrary::DoorTransmission(Source, Location, bDead ? BatonRest : Body->GetActorLocation());
	if (Transmission <= 0.f) return;
	Loudness *= Transmission;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bDead)
	{
		if (!bPermanentlyDead && !bReviving && Now > DeathTime && Loudness >= Definition->WakeThreshold
			&& FVector::DistSquared(Location, BatonRest) <= FMath::Square(Definition->WakeRadius))
		{
			bReviving = true;
			PlayBatonSound(Definition->RattleSound);
			SetComponentTickEnabled(true);
			GetWorld()->GetTimerManager().SetTimer(RevivalTimer, this, &ThisClass::Revive, Definition->RevivalDelay);
		}
		return;
	}
	// 警告后继续集中听音，不会因从静听切入警戒而突然听不见远处的第二声。
	const float Range = State == EUWWatchmanState::Patrol ? Definition->HearingRadius : Definition->ListeningRadius;
	// 仅对调查员的普通步行放宽响度限制，按脚底到落脚点的距离判断，蹲行不享受该规则。
	const bool bWalk = NoiseTag == UWGameplayTags::Noise::Movement::Walk.GetTag().GetTagName()
		&& Source->IsA<AUWInvestigatorCharacter>();
	const bool bHeard = bWalk
		? Definition->WalkHearingRadius > 0.f && FVector::DistSquared(Location, Body->GetNavAgentLocation())
			<= FMath::Square(FMath::Min(Range, Definition->WalkHearingRadius) * Transmission)
		: Loudness >= Definition->NoiseThreshold && FVector::DistSquared(Location, Body->GetActorLocation()) <= FMath::Square(Range * Transmission);
	if (!Body->AnomalyComponent->IsAnomalyReady() || !bHeard) return;
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(NoiseTag, false);
	// 摩擦声用推门者排除自身听觉，其他巡夜人只调查物品位置。
	if (Tag == UWGameplayTags::Noise::Interaction::Impact.GetTag() || Tag == UWGameplayTags::Noise::Interaction::Scrape.GetTag()
		|| Tag.MatchesTag(UWGameplayTags::Noise::Door::Root))
	{
		if (State == EUWWatchmanState::Execute) return;
		ImpactLocation = Location;
	}
	else
	{
		if (!FUWAnomalyConflictResolver::IsValidTarget(Body, Source) || !RecordNoise(Source, Location, Now)) return;
		// 落点附近的脚步不能中断正在进行的静听，否则宽限期内走一步就能掩盖持续的呼吸。
		if (ImpactLocation.IsSet() && GetWorld()->GetTimerManager().IsTimerActive(ListenTimer)
			&& Source->IsA<AUWInvestigatorCharacter>() && WithinReach(Source, Definition->InvestigationBreathRadius))
		{
			RefreshMemory();
			return;
		}
		ImpactLocation.Reset();
	}
	GetWorld()->GetTimerManager().ClearTimer(ListenTimer);
	RefreshMemory();
}

// 只有实际敲棍且宽限期已过，新的违规才会升级为追猎。
bool UUWWatchmanComponent::RecordNoise(AActor* Source, const FVector& Location, double Now)
{
	auto& Record = Records.FindOrAdd(Source);
	if (Now >= Record.Expiry)
	{
		Record = FUWWatchmanRecord{};
		Record.Expiry = Now + Definition->WarningWindow;
	}
	else if (Now - Record.LastNoise < Definition->MergeInterval)
	{
		return false;
	}
	Record.LastNoise = Now;
	Record.LastLocation = Location;
	if (Record.WarnedAt >= 0 && Now >= Record.WarnedAt + Definition->WarningGrace)
	{
		Record.bMarked = true;
		Record.Expiry = Now + Definition->LoseTrailAfter;
	}
	return true;
}

// 静听只检查实际在场的调查员。警告动作期间继续听，宽限结束后重新确认距离和遮挡。
void UUWWatchmanComponent::ListenForBreathing(double Now)
{
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		auto* Player = PC ? Cast<AUWInvestigatorCharacter>(PC->GetPawn()) : nullptr;
		if (!Player || !FUWAnomalyConflictResolver::IsValidTarget(GetOwner(), Player)) continue;
		const auto* Record = Records.Find(Player);
		if (Record && Now < Record->Expiry && (Record->bMarked || Record->WarnedAt < 0
			|| Now < Record->WarnedAt + Definition->WarningGrace)) continue;
		if (WithinReach(Player, Definition->InvestigationBreathRadius))
		{
			RecordNoise(Player, Player->GetActorLocation(), Now);
		}
	}
}

// 呼吸和接触只在近身范围内生效，墙壁和关闭的门会挡住处决。
bool UUWWatchmanComponent::WithinReach(const AActor* Target, float Radius, double* OutDistanceSquared) const
{
	const FVector From = GetOwner()->GetActorLocation();
	const FVector To = Target->GetActorLocation();
	// 角色按脚底量距，蹲下不会改变起手距离。视线仍从身体中心检测门墙。
	const auto* Character = Cast<ACharacter>(Target);
	const double DistanceSquared = Character
		? FVector::DistSquared(GetOwner<AUWAnomalyCharacter>()->GetNavAgentLocation(), Character->GetNavAgentLocation())
		: FVector::DistSquared(From, To);
	if (OutDistanceSquared) *OutDistanceSquared = DistanceSquared;
	if (DistanceSquared > FMath::Square(Radius))
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WatchmanReach), false, GetOwner());
	Query.AddIgnoredActor(Target);
	return !GetWorld()->LineTraceTestByChannel(From, To, ECC_Visibility, Query);
}

// 蓝图服务保留原入口，只有它负责驱动通行检查。
void UUWWatchmanComponent::Refresh()
{
	const auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!Body || !Definition || !Body->AnomalyComponent->IsAnomalyReady()) return;
	// 蓝图 Service 保持原节拍，只错开远处巡逻的目标维护与门检测。
	const float Score = Body->AnomalyComponent->GetActivitySignificance();
	const float Interval = Score >= 1.f ? 0.f : (Score >= .5f ? Definition->MediumRefreshInterval : Definition->FarRefreshInterval);
	if (Interval > 0.f)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (PatrolInterval != Interval)
		{
			PatrolInterval = Interval;
			NextPatrolRefresh = Now + FMath::FRandRange(0.f, Interval);
		}
		if (Now < NextPatrolRefresh) return;
		NextPatrolRefresh = FMath::Max(Now, NextPatrolRefresh + Interval);
	}
	else PatrolInterval = 0.f;

	TRACE_CPUPROFILER_EVENT_SCOPE(UW_WatchmanServiceWork);
	RefreshMemory();
	if (auto* AI = Cast<AUWWatchmanAIController>(Body->GetController())) AI->UpdateDoorPassage();
}

// 听觉、动作和静听事件只重选目标，避免在行为树切换移动任务前操作旧路径的门。
void UUWWatchmanComponent::RefreshMemory()
{
	RefreshTargets(nullptr);
}

// 更新听觉记忆，优先处理仍可出手的身体接触。
void UUWWatchmanComponent::RefreshTargets(AActor* ValidatedContact)
{
	using namespace UW::Watchman;
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* BB = Board();
	if (!Definition || !BB || Body->AnomalyComponent->IsAnomalyDead())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	auto& Timers = GetWorld()->GetTimerManager();
	const bool bListening = Timers.GetTimerRemaining(ListenTimer) > 0.f;
	if (ImpactLocation.IsSet() && bListening) ListenForBreathing(Now);
	auto* Contact = bActing ? nullptr : ContactTarget.Get();
	if (Contact && Contact != ValidatedContact && (!FUWAnomalyConflictResolver::IsValidTarget(Body, Contact)
		|| !WithinReach(Contact, Definition->SwingRadius)))
	{
		ContactTarget.Reset();
		Contact = nullptr;
	}
	AActor* Best = Contact;
	const FUWWatchmanRecord* Chosen = nullptr;
	int32 Priority = -1;
	bool bCanSwing = Contact != nullptr;
	for (auto It = Records.CreateIterator(); It; ++It)
	{
		auto* Target = It.Key().Get();
		auto& Record = It.Value();
		const bool bContact = Contact && Target == Contact;
		if (Now >= Record.Expiry || (!bContact && !FUWAnomalyConflictResolver::IsValidTarget(Body, Target)))
		{
			It.RemoveCurrent();
			continue;
		}
		double DistanceSquared = 0.;
		const bool bBreathing = Record.bMarked && (bContact || WithinReach(Target, Definition->BreathRadius, &DistanceSquared));
		if (bBreathing)
		{
			Record.LastLocation = Target->GetActorLocation();
			Record.Expiry = Now + Definition->LoseTrailAfter;
		}
		// 动作锁定或已确定接触目标时只维护记忆，不再比较其他目标。
		if (bActing || Contact) continue;
		const bool bNear = bBreathing && DistanceSquared <= FMath::Square(Definition->SwingRadius);
		// 物品能引开只掌握旧位置的巡夜人，不能盖过已听见的近身呼吸或待执行的警告。
		if (!bBreathing && Record.WarnedAt >= 0 && (ImpactLocation.IsSet() || !FAISystem::IsValidLocation(Record.LastLocation)))
		{
			continue;
		}
		// 先处理能出手的标记者，再听近身呼吸；远处同级声源按最新声音选取。
		const int32 Rank = Record.bMarked ? (bNear ? 4 : bBreathing ? 3 : 2) : (Record.WarnedAt < 0 ? 1 : 0);
		const bool bPrefer = Chosen && !bBreathing && Record.LastNoise != Chosen->LastNoise
			? Record.LastNoise > Chosen->LastNoise : Target == FocusTarget.Get();
		if (Rank > Priority || (Rank == Priority && bPrefer))
		{
			bCanSwing = bNear;
			Priority = Rank;
			Best = Target;
			Chosen = &Record;
		}
	}
	if (bActing) return;
	FocusTarget = Best;
	if (Best)
	{
		const bool bHunt = bCanSwing || (Chosen && Chosen->bMarked);
		if (bHunt && ImpactLocation.IsSet())
		{
			ImpactLocation.Reset();
			Timers.ClearTimer(ListenTimer);
		}
		State = bHunt ? EUWWatchmanState::Hunt : EUWWatchmanState::Alert;
		BB->SetValueAsVector(SoundKey, Chosen ? Chosen->LastLocation : Best->GetActorLocation());
	}
	else if (ImpactLocation.IsSet())
	{
		State = bListening ? EUWWatchmanState::InvestigateListen : EUWWatchmanState::Investigate;
		BB->SetValueAsVector(SoundKey, ImpactLocation.GetValue());
	}
	else
	{
		State = bListening ? EUWWatchmanState::Listen : EUWWatchmanState::Patrol;
		BB->ClearValue(SoundKey);
	}
	Body->AnomalyComponent->SetCriticalActivity(State != EUWWatchmanState::Patrol && State != EUWWatchmanState::Listen);
	Body->GetCharacterMovement()->MaxWalkSpeed = State == EUWWatchmanState::Hunt ? Definition->HuntSpeed
		: (State == EUWWatchmanState::Alert || State == EUWWatchmanState::Investigate) ? Definition->AlertSpeed : Definition->PatrolSpeed;
	BB->SetValueAsObject(TargetKey, Best);
	BB->SetValueAsBool(WarnKey, Chosen && Chosen->WarnedAt < 0);
	BB->SetValueAsBool(ExecuteKey, bCanSwing);
	BB->SetValueAsEnum(StateKey, static_cast<uint8>(State));
	BB->SetValueAsBool(ActingKey, false);
}

// 从数据资产已授予的能力中启动指定动作。
bool UUWWatchmanComponent::TryWatchmanAbility(FGameplayTag ActionTag)
{
	if (ActionTag != UWGameplayTags::Ability::Anomaly::Watchman::Warn && ActionTag != UWGameplayTags::Ability::Anomaly::Watchman::Execute)
	{
		return false;
	}
	return GetOwner<AUWAnomalyCharacter>()->Abilities->TryActivateAbilitiesByTag(FGameplayTagContainer(ActionTag), false);
}

// 直接碰撞只放行本次攻击的对象，其余目标仍需有效标记。
bool UUWWatchmanComponent::CanStrike(AActor* Target) const
{
	if (!FUWAnomalyConflictResolver::IsValidTarget(GetOwner(), Target)) return false;
	if (Target == ContactTarget.Get()) return true;
	const auto* Record = Records.Find(Target);
	return Record && Record->bMarked && GetWorld()->GetTimeSeconds() < Record->Expiry;
}

// 检查当前目标及动作所需的违规阶段。
bool UUWWatchmanComponent::CanStart(bool bExecute) const
{
	const auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* Target = FocusTarget.Get();
	if (!Definition || !Body->AnomalyComponent->IsAnomalyReady() || !Board() || bActing) return false;
	if (bExecute) return CanStrike(Target) && WithinReach(Target, Definition->SwingRadius);
	const auto* Record = Records.Find(Target);
	return Record && Record->WarnedAt < 0 && GetWorld()->GetTimeSeconds() < Record->Expiry
		&& FUWAnomalyConflictResolver::IsValidTarget(Body, Target);
}

// 固定本次挥棍目标，追猎以外的转向只使用声音位置。
UAnimMontage* UUWWatchmanComponent::BeginAction(bool bExecute)
{
	if (!CanStart(bExecute))
	{
		return nullptr;
	}
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* AI = CastChecked<AAIController>(Body->GetController());
	bActing = true;
	auto* Movement = Body->GetCharacterMovement();
	AI->StopMovement();
	const FVector Destination = bExecute ? FocusTarget->GetActorLocation() : Records.FindChecked(FocusTarget).LastLocation;
	const FVector Direction = Destination - Body->GetActorLocation();
	if (!Direction.IsNearlyZero())
	{
		Body->SetActorRotation(FRotator(0, Direction.Rotation().Yaw, 0));
	}
	if (bExecute)
	{
		// 停止寻路后只保留上一帧向前的惯性，由角色移动组件自然刹停。
		const FVector Forward = Body->GetActorForwardVector();
		Movement->Velocity = Forward * FMath::Max(0., FVector::DotProduct(Movement->GetLastUpdateVelocity(), Forward));
		State = EUWWatchmanState::Execute;
		PlayBatonSound(Definition->SwingSound);
	}
	else
	{
		Movement->StopMovementImmediately();
	}
	Board()->SetValueAsBool(UW::Watchman::ActingKey, true);
	Board()->SetValueAsEnum(UW::Watchman::StateKey, static_cast<uint8>(State));
	return bExecute ? Definition->ExecutionMontage.Get() : Definition->WarningMontage.Get();
}

// 仅结算实际被警棍扫中的合格目标，挥空时保留原有追猎记录。
bool UUWWatchmanComponent::ConsumeStrikeTarget(AActor* Target)
{
	if (!bActing || State != EUWWatchmanState::Execute || !CanStrike(Target)) return false;
	if (Target == ContactTarget.Get()) ContactTarget.Reset();
	Records.Remove(Target);
	return true;
}

// 无论动作结束还是取消都重新选择目标。
void UUWWatchmanComponent::FinishAction()
{
	if (State == EUWWatchmanState::Execute) ContactTarget.Reset();
	bActing = false;
	RefreshMemory();
}
