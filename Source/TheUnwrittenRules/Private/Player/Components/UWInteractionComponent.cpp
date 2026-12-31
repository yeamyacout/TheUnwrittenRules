#include "Player/Components/UWInteractionComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWPlayerController.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "GameplayTags/UWGameplayTags.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Player/Effects/UWGE_CarrySpeed.h"
#include "Player/UWInvestigatorCharacter.h"

namespace CarryState = UWGameplayTags::State::Investigator;

namespace
{
	const FName CarryHand(TEXT("hand_r"));
}

// 限制空闲检测频率，拿取后每帧在物理模拟前更新。
UUWInteractionComponent::UUWInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	PrimaryComponentTick.TickInterval = .05f;
}

// 物理手柄只有持物期间才需要更新。
void UUWInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	Player = Cast<AUWInvestigatorCharacter>(GetOwner());
	Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
	if (!Player || !Camera)
	{
		SetComponentTickEnabled(false);
		return;
	}
	Handle = NewObject<UPhysicsHandleComponent>(Player);
	Handle->RegisterComponent();
	Handle->AddTickPrerequisiteComponent(this);
	Handle->SetComponentTickEnabled(false);
	Handle->SetLinearStiffness(5000.f);
	Handle->SetLinearDamping(280.f);
	Handle->SetAngularStiffness(4500.f);
	Handle->SetAngularDamping(240.f);
	Handle->SetInterpolationSpeed(16.f);
}

// 能力和组件可能先后结束，重复清理不再次通知物品。
void UUWInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FinishInteraction(true);
	ReleaseItem(true);
	Super::EndPlay(EndPlayReason);
}

// 拒绝失控、死亡、翻越和未就绪的请求。
bool UUWInteractionComponent::CanInteract() const
{
	return Handle && Player->HasAuthority() && Player->IsLocallyControlled()
		&& !Player->IsConsumed() && !Player->IsVaulting() && Player->InputEnabled();
}

// 对外仍返回场景物体，部件交互由所属物体代表。
AActor* UUWInteractionComponent::GetInteractionTarget() const
{
	if (const auto* Part = Cast<UActorComponent>(ActiveTarget.Get())) return Part->GetOwner();
	return Cast<AActor>(ActiveTarget.Get());
}

// 优先使用射线命中的可交互部件，只有直接瞄准时才选中部件。
UObject* UUWInteractionComponent::FindTarget(FUWInteractionOption& Option, FVector* OutPoint) const
{
	const FVector Start = Camera->GetComponentLocation();
	const FVector Direction = Player->GetControlRotation().Vector();
	// 按眼睛到脚底的高度补足下视射线，站立和蹲伏使用相同的地面范围。
	const FVector Low(Start.X, Start.Y, FMath::Min(Start.Z, Player->GetNavAgentLocation().Z));
	const double Length = Direction.Z < 0. ? FMath::Sqrt(FMath::Square(double(Reach)) + FMath::Square(Start.Z - Low.Z)) : Reach;
	const FVector End = Start + Direction * Length;
	// 延长的射线仍受身体到接触点的最短距离限制。
	auto InReach = [&](const FVector& Point)
	{
		return FMath::PointDistToSegmentSquared(Point, Low, Start) <= FMath::Square(Reach);
	};
	FCollisionQueryParams Query(SCENE_QUERY_STAT(Interaction), false, Player);
	if (Held.IsValid()) Query.AddIgnoredActor(Held.Get());
	UWorld* World = GetWorld();
	FHitResult Center;
	World->LineTraceSingleByChannel(Center, Start, End, ECC_Visibility, Query);
	UObject* Direct = Center.GetComponent();
	if (!Direct || !Direct->Implements<UUWInteractable>()) Direct = Center.GetActor();
	if (IsValid(Direct) && Direct->Implements<UUWInteractable>() && InReach(Center.ImpactPoint))
	{
		if (OutPoint) *OutPoint = Center.ImpactPoint;
		Option = IUWInteractable::Execute_QueryInteraction(Direct, Player);
		return Option.Prompt.IsEmpty() ? nullptr : Direct;
	}
	if (AimAssistRadius <= 0.f) return nullptr;
	TArray<FHitResult> Candidates;
	World->SweepMultiByChannel(Candidates, Start, Center.bBlockingHit ? Center.ImpactPoint : End,
		FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(AimAssistRadius), Query,
		FCollisionResponseParams(ECR_Overlap));
	AActor* Best = nullptr;
	double BestScore = -1.;
	for (const FHitResult& Hit : Candidates)
	{
		AActor* Actor = Hit.GetActor();
		if (!IsValid(Actor) || !Actor->Implements<UUWInteractable>()) continue;
		// 小物件的球扫接触点接近轮廓切线，改向碰撞组件中心复查实际视线。
		const auto* Shape = Hit.GetComponent();
		if (!Shape) continue;
		const FVector Aim = Shape->Bounds.SphereRadius <= 2.f * AimAssistRadius ? Shape->Bounds.Origin : Hit.ImpactPoint;
		const FVector Offset = (Aim - Start).GetSafeNormal();
		const double Score = FVector::DotProduct(Offset, Direction);
		if (Score <= BestScore) continue;
		FHitResult Sight;
		World->LineTraceSingleByChannel(Sight, Start, Aim + Offset, ECC_Visibility, Query);
		if (Sight.GetActor() != Actor || !InReach(Sight.ImpactPoint)
			|| (Sight.GetComponent() && Sight.GetComponent()->Implements<UUWInteractable>())) continue;
		const auto Candidate = IUWInteractable::Execute_QueryInteraction(Actor, Player);
		if (!Candidate.Prompt.IsEmpty())
		{
			Option = Candidate;
			if (OutPoint) *OutPoint = Sight.ImpactPoint;
			Best = Actor;
			BestScore = Score;
		}
	}
	return Best;
}

// 目标不变时避免每帧重建文本和查询按键。
void UUWInteractionComponent::ShowPrompt(const FText& Text, EUWInteractionHint Hint, const FText& Secondary)
{
	const bool bCanThrow = Held.IsValid() && !PlacementStartZ.IsSet() && Held->Definition->bCanThrow;
	if (bLastCanThrow == bCanThrow && LastHint == Hint && LastPrompt.EqualTo(Text) && LastSecondary.EqualTo(Secondary)) return;
	bLastCanThrow = bCanThrow;
	LastPrompt = Text;
	LastSecondary = Secondary;
	LastHint = Hint;
	if (auto* PC = Cast<AUWPlayerController>(Player->GetController()))
	{
		PC->ShowInteractionPrompt(Text, Hint, Secondary, bCanThrow);
	}
}

// 按下时重新判定准心，拒绝上一轮检测留下的失效目标。
bool UUWInteractionComponent::StartInteraction()
{
	if (!CanInteract() || PlacementStartZ.IsSet()) return false;
	FUWInteractionOption Option;
	UObject* Target = FindTarget(Option, &InteractionAnchor);
	if (!IsValid(Target)) return false;
	ActiveTarget = Target;
	bTapOrHold = Option.bTapOrHold;
	Duration = Option.HoldSeconds;
	Elapsed = 0.f;
	if (!IUWInteractable::Execute_BeginInteraction(Target, Player) || !ActiveTarget.IsValid())
	{
		ActiveTarget.Reset();
		return false;
	}
	SetComponentTickInterval(0.f);
	if (Duration <= 0.f)
	{
		OnStopRequested.ExecuteIfBound(false);
	}
	return true;
}

// 持续操作追踪首次触碰的位置，不因门板自身旋转而中断。
bool UUWInteractionComponent::CanReachAnchor() const
{
	if (!ActiveTarget.IsValid()) return false;
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Low(Eye.X, Eye.Y, FMath::Min(Eye.Z, Player->GetNavAgentLocation().Z));
	if (FMath::PointDistToSegmentSquared(InteractionAnchor, Low, Eye) > FMath::Square(Reach)) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractionAnchor), false, Player);
	Query.AddIgnoredActor(GetInteractionTarget());
	if (Held.IsValid()) Query.AddIgnoredActor(Held.Get());
	return !GetWorld()->LineTraceTestByChannel(Eye, InteractionAnchor, ECC_Visibility, Query);
}

// 普通长按提前松手取消，轻按和持续操作正常结束。
void UUWInteractionComponent::ReleaseInteractionInput()
{
	OnStopRequested.ExecuteIfBound(!bTapOrHold || !CanInteract() || !CanReachAnchor());
}

// 次要操作与主交互共用目标检测，按键当帧重新检查距离、遮挡和操作资格。
bool UUWInteractionComponent::SecondaryInteraction()
{
	if (!CanInteract() || PlacementStartZ.IsSet()) return false;
	if (Held.IsValid())
	{
		DropHeldItem();
		return true;
	}
	if (OnStopRequested.IsBound()) return false;
	FUWInteractionOption Option;
	UObject* Target = FindTarget(Option);
	return IsValid(Target) && !Option.SecondaryPrompt.IsEmpty()
		&& IUWInteractable::Execute_SecondaryInteraction(Target, Player);
}

// 挂载时让右手驱动物品，暂停物理模拟和碰撞，避免与动画争夺位置。
bool UUWInteractionComponent::AttachToHand(AUWPhysicsInteractable& Item)
{
	auto* View = Player->GetFirstPersonMesh();
	if (!View || !View->DoesSocketExist(CarryHand)) return false;

	auto* Mesh = Item.Mesh.Get();
	const bool bSimulating = Mesh->IsSimulatingPhysics();
	if (bSimulating) Mesh->SetSimulatePhysics(false);
	if (!Mesh->AttachToComponent(View, FAttachmentTransformRules::SnapToTargetNotIncludingScale, CarryHand))
	{
		if (bSimulating) Mesh->SetSimulatePhysics(true);
		return false;
	}
	OriginalViewType = Mesh->FirstPersonPrimitiveType;
	Mesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	// 保留简单碰撞几何供主动扫描，手持时仍不参与外部查询或模拟。
	Mesh->bAlwaysCreatePhysicsState = true;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const FQuat Rotation = Item.Definition->HandRotation.Quaternion();
	Mesh->SetRelativeLocationAndRotation(Rotation.RotateVector(-Item.Definition->RightGrip), Rotation);
	return true;
}

// 轻放在下移前解除抓取，普通松手和投掷额外检查手部与眼睛之间的薄墙。
void UUWInteractionComponent::ReleaseGrip(AUWPhysicsInteractable* Item)
{
	if (!bHandAttached)
	{
		Handle->ReleaseComponent();
		Handle->SetComponentTickEnabled(false);
		return;
	}
	if (!Item) return;
	auto* Mesh = Item->Mesh.Get();
	Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Mesh->SetFirstPersonPrimitiveType(OriginalViewType);
	if (PlacementStartZ.IsSet()) return;

	const FVector Eye = Camera->GetComponentLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HandRelease), false, Player);
	Query.AddIgnoredActor(Item);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Eye, Item->GetActorLocation(), FQuat::Identity,
		ECC_Visibility, FCollisionShape::MakeSphere(Mesh->Bounds.SphereRadius), Query))
	{
		Mesh->SetWorldLocation(Hit.Location, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

// 物品只能通过当前拾取操作启动数据资产授予的持物能力。
bool UUWInteractionComponent::RequestCarry(AUWPhysicsInteractable* Item)
{
	if (ActiveTarget.Get() != Item || !Held.IsExplicitlyNull()) return false;
	const FGameplayTagContainer Tags(UWGameplayTags::Ability::Investigator::Carry.GetTag());
	Player->GetAbilitySystemComponent()->TryActivateAbilitiesByTag(Tags, false);
	return Held.Get() == Item;
}

// 双手物品占用两只手，重量只控制冲刺限制。
bool UUWInteractionComponent::HasFreeHand() const
{
	return !Held.IsValid() || !Held->Definition->bTwoHanded;
}

// 按数据资产选择抓取方式，并在抓取成功后应用移速效果。
bool UUWInteractionComponent::StartCarry()
{
	auto* Item = Cast<AUWPhysicsInteractable>(ActiveTarget.Get());
	if (!Item || !Item->Definition || !Held.IsExplicitlyNull()) return false;
	const auto* Config = Item->Definition.Get();
	if (Config->CarryMode == EUWCarryMode::AttachToHand)
	{
		if (!AttachToHand(*Item)) return false;
		bHandAttached = true;
	}
	else
	{
		if (!Item->Mesh->IsSimulatingPhysics()) return false;
		Handle->GrabComponentAtLocationWithRotation(Item->Mesh, NAME_None, Item->GetActorLocation(), Item->GetActorRotation());
		if (Handle->GetGrabbedComponent() != Item->Mesh) return false;
		Handle->SetComponentTickEnabled(true);
	}
	Held = Item;
	Item->GrabbedBy(Player);
	DistanceOffset = 0.f;
	auto* ASC = Player->GetAbilitySystemComponent();
	bHeavy = Config->bHeavy;
	if (bHeavy)
	{
		ASC->AddLooseGameplayTag(CarryState::HoldingHeavy);
		ASC->AddLooseGameplayTag(CarryState::BlockSprint);
	}
	if (!FMath::IsNearlyEqual(Config->MoveSpeedMultiplier, 1.f))
	{
		auto Spec = ASC->MakeOutgoingSpec(UUWGE_CarrySpeed::StaticClass(), 1.f, ASC->MakeEffectContext());
		Spec.Data->SetSetByCallerMagnitude(UWGameplayTags::Data::Investigator::CarrySpeed, Config->MoveSpeedMultiplier);
		SpeedEffect = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
	CarryElapsed = 0.f;
	NextPrompt = 0.f;
	return true;
}

// 碰撞体向下扫到的第一个实心支撑面决定能否轻放，起点略微上移以容纳贴地误差。
bool UUWInteractionComponent::FindPlacement(double& OutZ) const
{
	const auto* Item = Held.Get();
	if (!Item) return false;
	auto* Mesh = Item->Mesh.Get();
	const FVector Origin = Mesh->GetComponentLocation();
	const FVector Eye = Camera->GetComponentLocation();
	const bool bReachDown = bHandAttached && Player->bIsCrouched && Player->GetControlRotation().Vector().Z <= -.65;
	// 蹲下低头时允许从右手向脚边递送，最远不越过脚下的台阶。
	double Range = Item->Definition->QuietDropHeight;
	if (PlacementStartZ.IsSet()) Range = FMath::Max(0., Origin.Z - PlacementEndZ) + 2.;
	else if (bReachDown) Range = FMath::Max(Range, FMath::Min(70., Origin.Z - Player->GetNavAgentLocation().Z + 5.));
	FComponentQueryParams Query(SCENE_QUERY_STAT(ItemSupport), Player);
	Query.AddIgnoredActor(Item);
	Query.bIgnoreTouches = true;
	TArray<FHitResult> Hits;
	const FVector Start = Origin + FVector::UpVector * 2.;
	if (!GetWorld()->ComponentSweepMulti(Hits, Mesh, Start, Origin - FVector::UpVector * (Range + .1),
		Mesh->GetComponentQuat(), Query)) return false;
	const FHitResult& Hit = Hits[0];
	const auto* Support = Hit.GetComponent();
	if (!Hit.IsValidBlockingHit() || Hit.Distance > Range + 2. || Hit.ImpactNormal.Z < .7 || !Support
		|| !Support->IsPhysicsCollisionEnabled() || Support->IsSimulatingPhysics()
		|| !Support->GetComponentVelocity().IsNearlyZero()) return false;
	if (FVector::DistSquared(Eye, Origin) > FMath::Square(Reach)
		// 手柄在 UpdateCarry 已经检查过同一条视线，脱离手柄后的下放仍须复查。
		|| ((bHandAttached || PlacementStartZ.IsSet()) && GetWorld()->LineTraceTestByChannel(Eye, Origin, ECC_Visibility, Query))) return false;
	// 留少量间隙，最后由真实的刚体接触产生一次轻响。
	OutZ = Start.Z - Hit.Distance + .5;
	return true;
}

// 同一行提示环境操作、右键轻放或放下，以及可用的投掷键。
void UUWInteractionComponent::RefreshPrompt()
{
	FUWInteractionOption Option;
	if (!OnStopRequested.IsBound()) FindTarget(Option);
	if (Held.IsValid())
	{
		double Z;
		Option.SecondaryPrompt = FindPlacement(Z) ? NSLOCTEXT("UWInteraction", "Place", "轻放")
			: NSLOCTEXT("UWInteraction", "Drop", "放下");
	}
	const auto Hint = !Option.bShowPrimaryKey ? EUWInteractionHint::Status
		: Option.HoldSeconds > 0.f && !Option.bTapOrHold ? EUWInteractionHint::Hold : EUWInteractionHint::Tap;
	ShowPrompt(Option.Prompt, Hint, Option.SecondaryPrompt);
}

// 只有主动放下才会进入短暂的受控下放，期间保留持物能力和移速限制。
void UUWInteractionComponent::DropHeldItem()
{
	auto* Item = Held.Get();
	if (!UpdateCarry())
	{
		OnCarryStopRequested.ExecuteIfBound(true);
		return;
	}
	if (!FindPlacement(PlacementEndZ))
	{
		OnCarryStopRequested.ExecuteIfBound(false);
		return;
	}

	auto* Mesh = Item->Mesh.Get();
	PlacementStartZ = Mesh->GetComponentLocation().Z;
	CarryElapsed = 0.f;
	ReleaseGrip(Item);
	if (!bHandAttached) Mesh->SetSimulatePhysics(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ShowPrompt(FText::GetEmpty());
}

// 每帧复查沿途碰撞和落点，目标移开、被挡住或失去控制时立即恢复真实掉落。
void UUWInteractionComponent::UpdatePlacement()
{
	double Z;
	if (!FindPlacement(Z) || FMath::Abs(Z - PlacementEndZ) > 1.)
	{
		OnCarryStopRequested.ExecuteIfBound(true);
		return;
	}
	const float Alpha = FMath::SmoothStep(0.f, Held->Definition->PlacementDuration, CarryElapsed);
	FVector Location = Held->GetActorLocation();
	Location.Z = FMath::Lerp(PlacementStartZ.GetValue(), PlacementEndZ, double(Alpha));
	Held->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	if (Alpha >= 1.f) OnCarryStopRequested.ExecuteIfBound(false);
}

// 统一解除持物约束，主动投掷才会施加冲量。
void UUWInteractionComponent::ReleaseItem(bool bCancelled)
{
	OnCarryStopRequested.Unbind();
	if (Held.IsExplicitlyNull()) return;
	auto* Item = Held.Get();
	Held.Reset();
	if (!OnStopRequested.IsBound()) SetComponentTickInterval(.05f);
	ShowPrompt(FText::GetEmpty());
	const bool bPlaced = PlacementStartZ.IsSet();
	if (!bPlaced) ReleaseGrip(Item);
	PlacementStartZ.Reset();
	if (Item)
	{
		if (bPlaced || bHandAttached)
		{
			Item->Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Item->Mesh->SetSimulatePhysics(true);
		}
		using ERelease = AUWPhysicsInteractable::ERelease;
		const auto Mode = bCancelled ? ERelease::Free : bThrowPending ? ERelease::Throw
			: bPlaced ? ERelease::Place : ERelease::Drop;
		Item->ReleasedBy(Player, Mode);
		if (Mode == ERelease::Throw)
		{
			Item->Mesh->AddImpulse(Player->GetControlRotation().Vector() * Item->Definition->ThrowImpulse);
		}
	}
	bHandAttached = false;
	bThrowPending = false;
	auto* ASC = Player->GetAbilitySystemComponent();
	if (SpeedEffect.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(SpeedEffect);
		SpeedEffect.Invalidate();
	}
	if (bHeavy)
	{
		ASC->RemoveLooseGameplayTag(CarryState::HoldingHeavy);
		ASC->RemoveLooseGameplayTag(CarryState::BlockSprint);
		bHeavy = false;
	}
}

// 在回调前清空操作状态，避免蓝图销毁物品时重复结算。
void UUWInteractionComponent::FinishInteraction(bool bCancelled)
{
	OnStopRequested.Unbind();
	UObject* Target = ActiveTarget.Get();
	ActiveTarget.Reset();
	bTapOrHold = false;
	if (Held.IsValid()) NextPrompt = 0.f;
	else
	{
		SetComponentTickInterval(.05f);
		ShowPrompt(FText::GetEmpty());
	}
	if (IsValid(Target))
	{
		if (bCancelled) IUWInteractable::Execute_CancelInteraction(Target, Player);
		else IUWInteractable::Execute_CompleteInteraction(Target, Player);
	}
}

// 投掷与放下共享结束流程，无法投掷的物品仍然留在手中。
bool UUWInteractionComponent::ThrowHeldItem()
{
	if (PlacementStartZ.IsSet() || !Held.IsValid() || !Held->Definition->bCanThrow
		|| !OnCarryStopRequested.IsBound()) return false;
	bThrowPending = true;
	OnCarryStopRequested.Execute(false);
	return true;
}

// 返回本次抓取的有效物品。
AUWPhysicsInteractable* UUWInteractionComponent::GetHeldItem() const
{
	return Held.Get();
}

// 在物品配置距离附近小幅前后调节。
void UUWInteractionComponent::AdjustDistance(float Steps)
{
	if (Held.IsValid())
	{
		DistanceOffset = FMath::Clamp(DistanceOffset + Steps * 4.f, -DistanceAdjustment, DistanceAdjustment);
	}
}

// 按照视角和持物距离移动物理手柄。
FTransform UUWInteractionComponent::CarryGoal(const UUWPhysicsItemDefinition& Config) const
{
	const FRotator View = Player->GetControlRotation().GetNormalized();
	const FRotator Facing(0, View.Yaw, 0);
	const FVector Aim = FRotator(FMath::Clamp(View.Pitch, -42., 45.), View.Yaw, 0).Vector();
	const FVector Goal = Camera->GetComponentLocation() + Aim * (Config.HoldDistance + DistanceOffset)
		+ Facing.RotateVector(FVector(0, Config.bTwoHanded ? 0 : 20, -25));
	return FTransform(Facing, Goal);
}

// 将滚轮调节后的距离映射到持物动画的收臂和前伸两端。
UAnimSequence* UUWInteractionComponent::GetHandAnimation(float& OutReach) const
{
	if (!bHandAttached || PlacementStartZ.IsSet() || !Held.IsValid()) return nullptr;
	const auto* Config = Held->Definition.Get();
	const auto& Range = Config->HoldAnimationRange;
	OutReach = FMath::GetMappedRangeValueClamped(FVector2f(Range.Min, Range.Max), FVector2f(0.f, 1.f),
		Config->HoldDistance + DistanceOffset);
	return Config->HoldAnimation;
}

// 物理手柄模式才让手腕追随物品，手部挂载模式由骨骼带动物品。
bool UUWInteractionComponent::GetGripTargets(FVector& OutRightWorld, FVector& OutLeftWorld, bool& bOutTwoHands) const
{
	if (bHandAttached || !Held.IsValid()) return false;
	const auto* Config = Held->Definition.Get();
	const FTransform& Pose = Held->GetActorTransform();
	OutRightWorld = Pose.TransformPositionNoScale(Config->RightGrip);
	OutLeftWorld = Pose.TransformPositionNoScale(Config->LeftGrip);
	bOutTwoHands = Config->bTwoHanded;
	return true;
}

// 物体保持直立，俯仰受到限制，避免向下看时把重物拖到脚底。
bool UUWInteractionComponent::UpdateCarry()
{
	auto* Item = Held.Get();
	if (!Item) return false;
	if (bHandAttached) return Item->Mesh->GetAttachParent() == Player->GetFirstPersonMesh()
		&& Item->Mesh->GetAttachSocketName() == CarryHand;
	if (!Item->Mesh->IsSimulatingPhysics() || Handle->GetGrabbedComponent() != Item->Mesh) return false;
	const FVector Eye = Camera->GetComponentLocation();
	const FTransform Goal = CarryGoal(*Item->Definition);
	const FVector Actual = Item->GetActorLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HeldItem), false, Player);
	Query.AddIgnoredActor(Item);
	if (FVector::DistSquared(Actual, Eye) > FMath::Square(Reach + BreakDistance)
		|| GetWorld()->LineTraceTestByChannel(Eye, Actual, ECC_Visibility, Query)
		|| (CarryElapsed > .5f && FVector::DistSquared(Actual, Goal.GetLocation()) > FMath::Square(BreakDistance)))
	{
		return false;
	}
	Handle->SetTargetLocationAndRotation(Goal.GetLocation(), Goal.Rotator());
	return true;
}

// 独立更新抓取约束与环境交互进度，让持物期间的门也能接收按住和松开。
void UUWInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!CanInteract())
	{
		OnStopRequested.ExecuteIfBound(true);
		OnCarryStopRequested.ExecuteIfBound(true);
		ShowPrompt(FText::GetEmpty());
		return;
	}
	if (OnCarryStopRequested.IsBound())
	{
		CarryElapsed += DeltaTime;
		if (PlacementStartZ.IsSet()) UpdatePlacement();
		else if (!UpdateCarry()) OnCarryStopRequested.ExecuteIfBound(true);
	}

	if (Held.IsValid())
	{
		if (!PlacementStartZ.IsSet() && CarryElapsed >= NextPrompt)
		{
			NextPrompt = CarryElapsed + .05f;
			RefreshPrompt();
		}
	}
	else if (!OnStopRequested.IsBound()) RefreshPrompt();
	if (!OnStopRequested.IsBound()) return;
	Elapsed += DeltaTime;
	if (bTapOrHold)
	{
		if (!CanReachAnchor()) OnStopRequested.ExecuteIfBound(true);
		else if (Duration > 0.f && Elapsed >= Duration)
		{
			// 仅在越过长按阈值时启动一次，之后等待玩家松手。
			Duration = 0.f;
			IUWInteractable::Execute_UpdateInteraction(ActiveTarget.Get(), Player, 1.f);
		}
		return;
	}
	FUWInteractionOption Current;
	if (!ActiveTarget.IsValid() || FindTarget(Current) != ActiveTarget.Get())
	{
		OnStopRequested.ExecuteIfBound(true);
		return;
	}
	const float Progress = FMath::Min(Elapsed / Duration, 1.f);
	IUWInteractable::Execute_UpdateInteraction(ActiveTarget.Get(), Player, Progress);
	if (Progress >= 1.f) OnStopRequested.ExecuteIfBound(false);
}
