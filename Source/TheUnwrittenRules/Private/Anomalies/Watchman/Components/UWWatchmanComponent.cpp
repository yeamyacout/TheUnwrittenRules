#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"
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
		Body->AnomalyComponent->OnAnomalyReady.AddUniqueDynamic(this, &ThisClass::Refresh);
		Body->AnomalyComponent->OnAnomalyDeath.AddUniqueDynamic(this, &ThisClass::Died);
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
		Body->AnomalyComponent->OnAnomalyReady.RemoveDynamic(this, &ThisClass::Refresh);
		Body->AnomalyComponent->OnAnomalyDeath.RemoveDynamic(this, &ThisClass::Died);
		Body->OnActorEndOverlap.RemoveDynamic(this, &ThisClass::LeftZone);
		Body->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::ControllerChanged);
	}
	Records.Reset();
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
	GetWorld()->GetTimerManager().ClearTimer(MemoryTimer);
	Records.Reset();
	FocusTarget.Reset();
	State = EUWWatchmanState::Patrol;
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
		GetWorld()->GetTimerManager().SetTimer(ListenTimer, this, &ThisClass::Refresh,
			FMath::FRandRange(Definition->ListenMin, Definition->ListenMax), false);
		Refresh();
	}
}

// 由听觉回调提交责任人和发声位置，按来源独立记账。
void UUWWatchmanComponent::Hear(AActor* Source, const FVector& Location, float Loudness, FName NoiseTag)
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!Definition || !Body->HasAuthority() || !IsValid(Source) || Source == Body || Source->GetWorld() != GetWorld()
		|| Source->IsActorBeingDestroyed() || Location.ContainsNaN() || !FMath::IsFinite(Loudness))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Body->AnomalyComponent->IsAnomalyDead())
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
			<= FMath::Square(FMath::Min(Range, Definition->WalkHearingRadius))
		: Loudness >= Definition->NoiseThreshold && FVector::DistSquared(Location, Body->GetActorLocation()) <= FMath::Square(Range);
	if (!Body->AnomalyComponent->IsAnomalyReady() || !bHeard
		|| !FUWAnomalyConflictResolver::IsValidTarget(Body, Source))
	{
		return;
	}
	auto& Record = Records.FindOrAdd(Source);
	if (Now >= Record.Expiry)
	{
		Record = FUWWatchmanRecord{};
		Record.Expiry = Now + Definition->WarningWindow;
	}
	else if (Now - Record.LastNoise < Definition->MergeInterval)
	{
		return;
	}
	Record.LastNoise = Now;
	Record.LastLocation = Location;
	if (Record.WarnedAt >= 0 && Now >= Record.WarnedAt + Definition->WarningGrace)
	{
		Record.bMarked = true;
		Record.Expiry = Now + Definition->LoseTrailAfter;
	}
	GetWorld()->GetTimerManager().ClearTimer(ListenTimer);
	Refresh();
}

// 呼吸和接触只在近身范围内生效，墙壁和关闭的门会挡住处决。
bool UUWWatchmanComponent::WithinReach(const AActor* Target, float Radius) const
{
	const FVector From = GetOwner()->GetActorLocation();
	const FVector To = Target->GetActorLocation();
	if (FVector::DistSquared(From, To) > FMath::Square(Radius))
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WatchmanReach), false, GetOwner());
	Query.AddIgnoredActor(Target);
	return !GetWorld()->LineTraceTestByChannel(From, To, ECC_Visibility, Query);
}

// 清理过期记录，仅在追猎目标进入呼吸距离时获取近身位置。
void UUWWatchmanComponent::Refresh()
{
	using namespace UW::Watchman;
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* BB = Board();
	if (!Definition || !BB || Body->AnomalyComponent->IsAnomalyDead())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	AActor* Best = nullptr;
	const FUWWatchmanRecord* Chosen = nullptr;
	int32 Priority = -1;
	bool bCanSwing = false;
	for (auto It = Records.CreateIterator(); It; ++It)
	{
		auto* Target = It.Key().Get();
		auto& Record = It.Value();
		if (!FUWAnomalyConflictResolver::IsValidTarget(Body, Target) || Now >= Record.Expiry)
		{
			It.RemoveCurrent();
			continue;
		}
		const bool bBreathing = Record.bMarked && WithinReach(Target, Definition->BreathRadius);
		bool bNear = false;
		if (bBreathing)
		{
			Record.LastLocation = Target->GetActorLocation();
			bNear = FVector::DistSquared(Body->GetActorLocation(), Record.LastLocation) <= FMath::Square(Definition->SwingRadius);
			Record.Expiry = Now + Definition->LoseTrailAfter;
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
	auto& Timers = GetWorld()->GetTimerManager();
	if (Records.IsEmpty())
	{
		Timers.ClearTimer(MemoryTimer);
	}
	else if (!Timers.IsTimerActive(MemoryTimer))
	{
		Timers.SetTimer(MemoryTimer, this, &ThisClass::Refresh, 0.1f, true);
	}
	// 动作期间持续接收其他声源，但锁住本次目标，结束后再由黑板切换。
	if (bActing)
	{
		return;
	}
	FocusTarget = Best;
	if (Chosen)
	{
		State = Chosen->bMarked ? EUWWatchmanState::Hunt : EUWWatchmanState::Alert;
		BB->SetValueAsVector(SoundKey, Chosen->LastLocation);
	}
	else
	{
		State = Timers.GetTimerRemaining(ListenTimer) > 0.f ? EUWWatchmanState::Listen : EUWWatchmanState::Patrol;
		BB->ClearValue(SoundKey);
	}
	Body->GetCharacterMovement()->MaxWalkSpeed = State == EUWWatchmanState::Hunt ? Definition->HuntSpeed
		: State == EUWWatchmanState::Alert ? Definition->AlertSpeed : Definition->PatrolSpeed;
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

// 检查当前目标及动作所需的违规阶段。
bool UUWWatchmanComponent::CanStart(bool bExecute) const
{
	const auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* Target = FocusTarget.Get();
	const auto* Record = Records.Find(Target);
	if (!Definition || !Body->AnomalyComponent->IsAnomalyReady() || !Board() || bActing
		|| !Record || GetWorld()->GetTimeSeconds() >= Record->Expiry || !FUWAnomalyConflictResolver::IsValidTarget(Body, Target))
	{
		return false;
	}
	return bExecute ? Record->bMarked && WithinReach(Target, Definition->SwingRadius) : Record->WarnedAt < 0;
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

// 只按实际命中的对象核对标记，挥空或碰到无标记者时保留原追猎记录。
bool UUWWatchmanComponent::ConsumeStrikeTarget(AActor* Target)
{
	const auto* Record = Records.Find(Target);
	if (!bActing || State != EUWWatchmanState::Execute || !Record || !Record->bMarked
		|| GetWorld()->GetTimeSeconds() >= Record->Expiry || !FUWAnomalyConflictResolver::IsValidTarget(GetOwner(), Target))
	{
		return false;
	}
	Records.Remove(Target);
	return true;
}

// 无论动作结束还是取消都重新选择目标。
void UUWWatchmanComponent::FinishAction()
{
	bActing = false;
	Refresh();
}
