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
	Super::EndPlay(EndPlayReason);
}

// 目标必须真实可见，辅助检测也不能穿过门或墙。
AActor* UUWInteractionComponent::FindTarget(FUWInteractionOption& Option) const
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
	UWorld* World = GetWorld();
	FHitResult Center;
	World->LineTraceSingleByChannel(Center, Start, End, ECC_Visibility, Query);
	AActor* Direct = Center.GetActor();
	if (IsValid(Direct) && Direct->Implements<UUWInteractable>() && InReach(Center.ImpactPoint))
	{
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
		if (Sight.GetActor() != Actor || !InReach(Sight.ImpactPoint)) continue;
		const auto Candidate = IUWInteractable::Execute_QueryInteraction(Actor, Player);
		if (!Candidate.Prompt.IsEmpty())
		{
			Option = Candidate;
			Best = Actor;
			BestScore = Score;
		}
	}
	return Best;
}

// 目标不变时避免每帧重建文本和查询按键。
void UUWInteractionComponent::ShowPrompt(const FText& Text, bool bHold, bool bThrow)
{
	if (bLastThrow == bThrow && bLastHold == bHold && LastPrompt.EqualTo(Text)) return;
	LastPrompt = Text;
	bLastHold = bHold;
	bLastThrow = bThrow;
	if (auto* PC = Cast<AUWPlayerController>(Player->GetController()))
	{
		PC->ShowInteractionPrompt(Text, bHold, bThrow);
	}
}

// 按下时重新判定准心，拒绝上一轮检测留下的失效目标。
bool UUWInteractionComponent::StartInteraction()
{
	if (!Handle || !Player->HasAuthority() || Player->IsConsumed() || Player->IsVaulting() || !Player->InputEnabled()) return false;
	FUWInteractionOption Option;
	AActor* Target = FindTarget(Option);
	if (!IsValid(Target)) return false;
	ActiveTarget = Target;
	Duration = Option.HoldSeconds;
	Elapsed = 0.f;
	if (!IUWInteractable::Execute_BeginInteraction(Target, Player) || !ActiveTarget.IsValid())
	{
		ActiveTarget.Reset();
		return false;
	}
	SetComponentTickInterval(0.f);
	if (!Held.IsValid() && Duration <= 0.f)
	{
		OnStopRequested.ExecuteIfBound(false);
	}
	return true;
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
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const FQuat Rotation = Item.Definition->HandRotation.Quaternion();
	Mesh->SetRelativeLocationAndRotation(Rotation.RotateVector(-Item.Definition->RightGrip), Rotation);
	return true;
}

// 从眼睛向手部检查释放空间，避免手穿过薄墙时把物品投到墙后。
void UUWInteractionComponent::DetachFromHand(AUWPhysicsInteractable& Item)
{
	auto* Mesh = Item.Mesh.Get();
	Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Mesh->SetFirstPersonPrimitiveType(OriginalViewType);
	const FVector Eye = Camera->GetComponentLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(HandRelease), false, Player);
	Query.AddIgnoredActor(&Item);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Eye, Item.GetActorLocation(), FQuat::Identity,
		ECC_Visibility, FCollisionShape::MakeSphere(Mesh->Bounds.SphereRadius), Query))
	{
		Mesh->SetWorldLocation(Hit.Location, false, nullptr, ETeleportType::TeleportPhysics);
	}
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetSimulatePhysics(true);
}

// 按数据资产选择抓取方式，两条路径共用持有标签和移速效果。
bool UUWInteractionComponent::StartCarry(AUWPhysicsInteractable* Item)
{
	if (!IsValid(Item) || ActiveTarget.Get() != Item || !Item->Definition || !Held.IsExplicitlyNull()) return false;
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
	ASC->AddLooseGameplayTag(CarryState::Holding);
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
	ShowPrompt(NSLOCTEXT("UWInteraction", "Drop", "放下"), false, Config->bCanThrow);
	return true;
}

// 统一解除持物约束，主动投掷才会施加冲量。
void UUWInteractionComponent::ReleaseItem(bool bCancelled)
{
	auto* Item = Held.Get();
	Held.Reset();
	if (bHandAttached)
	{
		bHandAttached = false;
		if (Item) DetachFromHand(*Item);
	}
	else
	{
		Handle->ReleaseComponent();
		Handle->SetComponentTickEnabled(false);
	}
	if (Item)
	{
		const bool bThrow = bThrowPending && !bCancelled;
		Item->ReleasedBy(Player, bThrow);
		if (bThrow)
		{
			Item->Mesh->AddImpulse(Player->GetControlRotation().Vector() * Item->Definition->ThrowImpulse);
		}
	}
	bThrowPending = false;
	auto* ASC = Player->GetAbilitySystemComponent();
	ASC->RemoveLooseGameplayTag(CarryState::Holding);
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
	AActor* Target = ActiveTarget.Get();
	ActiveTarget.Reset();
	if (!Held.IsExplicitlyNull()) ReleaseItem(bCancelled);
	SetComponentTickInterval(.05f);
	ShowPrompt(FText::GetEmpty());
	if (IsValid(Target))
	{
		if (bCancelled) IUWInteractable::Execute_CancelInteraction(Target, Player);
		else IUWInteractable::Execute_CompleteInteraction(Target, Player);
	}
}

// 投掷与放下共享结束流程，无法投掷的物品仍然留在手中。
bool UUWInteractionComponent::ThrowHeldItem()
{
	if (!Held.IsValid() || !Held->Definition->bCanThrow || !OnStopRequested.IsBound()) return false;
	bThrowPending = true;
	OnStopRequested.Execute(false);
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
	if (!bHandAttached || !Held.IsValid()) return nullptr;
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
		|| (Elapsed > .5f && FVector::DistSquared(Actual, Goal.GetLocation()) > FMath::Square(BreakDistance)))
	{
		return false;
	}
	Handle->SetTargetLocationAndRotation(Goal.GetLocation(), Goal.Rotator());
	return true;
}

// 持物独立于准心，长按则必须持续对准同一目标。
void UUWInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Player->IsLocallyControlled() || Player->IsConsumed() || !Player->InputEnabled() || Player->IsVaulting())
	{
		OnStopRequested.ExecuteIfBound(true);
		ShowPrompt(FText::GetEmpty());
		return;
	}
	if (OnStopRequested.IsBound())
	{
		Elapsed += DeltaTime;
		if (!Held.IsExplicitlyNull())
		{
			if (!UpdateCarry()) OnStopRequested.ExecuteIfBound(true);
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
		return;
	}
	FUWInteractionOption Option;
	FindTarget(Option);
	ShowPrompt(Option.Prompt, Option.HoldSeconds > 0.f);
}
