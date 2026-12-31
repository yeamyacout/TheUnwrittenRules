#include "Gameplay/Interaction/UWPhysicsInteractable.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

// 创建参与场景碰撞和物理模拟的物品主体。
AUWPhysicsInteractable::AUWPhysicsInteractable()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(true);
	Mesh->SetNotifyRigidBodyCollision(true);
	Mesh->SetUseCCD(true);
}

// 物理体创建后统一从数据资产设置质量。
void AUWPhysicsInteractable::BeginPlay()
{
	Super::BeginPlay();
	if (Definition)
	{
		Mesh->SetMassOverrideInKg(NAME_None, Definition->MassKg);
		OriginalPawnResponse = Mesh->GetCollisionResponseToChannel(ECC_Pawn);
		if (Definition->bLockWhenSettled && Mesh->IsSimulatingPhysics())
		{
			// 初次落地只与环境碰撞，避免角色先一步将物品踢走。
			Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			WatchMotion();
		}
		Mesh->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnImpact);
	}
}

// 支撑物单独离场时唤醒其上方物品，整个世界退出时无需再启动物理模拟。
void AUWPhysicsInteractable::EndPlay(EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed || Reason == EEndPlayReason::RemovedFromWorld) ReleaseStack();
	Super::EndPlay(Reason);
}

// 固定在地上的物品仍可被准心选中。
FUWInteractionOption AUWPhysicsInteractable::QueryInteraction_Implementation(APawn* User) const
{
	FUWInteractionOption Option;
	const auto* Interaction = User ? User->FindComponentByClass<UUWInteractionComponent>() : nullptr;
	if (Definition && !Holder.IsValid() && (bSettled || Mesh->IsSimulatingPhysics())
		&& (!Interaction || !Interaction->GetHeldItem()))
	{
		Option.Prompt = NSLOCTEXT("UWInteraction", "PickUp", "拿起");
	}
	return Option;
}

// 建立物理手柄前恢复模拟，抓取失败则恢复原来的固定状态。
bool AUWPhysicsInteractable::BeginInteraction_Implementation(APawn* User)
{
	auto* Interaction = User ? User->FindComponentByClass<UUWInteractionComponent>() : nullptr;
	if (!Interaction || Interaction->GetHeldItem() || !Definition || Holder.IsValid()) return false;
	if (!bSettled || Definition->CarryMode == EUWCarryMode::AttachToHand) return Interaction->RequestCarry(this);

	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Mesh->SetSimulatePhysics(true);
	if (Interaction->RequestCarry(this)) return true;
	Settle();
	return false;
}

// 只有低速且已有稳定支撑的普通掉落物可以在完全落稳前交给门。
AUWPhysicsInteractable::EDoorPushState AUWPhysicsInteractable::GetDoorPushState(const AUWDoor& Door) const
{
	using EState = EDoorPushState;
	if (!Definition || !Definition->bPushable || Definition->MaxPushSpeed <= 0.f || Holder.IsValid())
		return EState::Blocked;
	if (bSettled) return EState::Ready;
	if (!Mesh->IsSimulatingPhysics() || !Definition->bLockWhenSettled) return EState::Blocked;
	if (PushDoor.IsValid()) return PushDoor.Get() == &Door ? EState::Ready : EState::Blocked;
	if (PendingRelease == ERelease::Throw || PendingRelease == ERelease::ThrowSpent) return EState::Blocked;

	// 先筛掉快速弹跳与翻滚，避免在空中或抛物线顶点接管。
	if (Mesh->GetPhysicsLinearVelocity().SizeSquared() > FMath::Square(35.)
		|| Mesh->GetPhysicsAngularVelocityInDegrees().SizeSquared() > FMath::Square(60.))
		return EState::Waiting;

	const auto* Ground = FindSupport();
	return Ground && !Ground->IsSimulatingPhysics() && !Cast<APawn>(Ground->GetOwner())
		? EState::Ready : EState::Waiting;
}

// 让物品真正参与刚体接触，离开门扇后由原来的落稳计时器收回模拟。
void AUWPhysicsInteractable::BeginDoorPush(AUWDoor& Door, APawn* Pusher)
{
	if (PushDoor.Get() == &Door)
	{
		Releaser = Pusher;
		return;
	}
	bSettled = false;
	PushDoor = &Door;
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, OriginalPawnResponse);
	if (!Mesh->IsSimulatingPhysics()) Mesh->SetSimulatePhysics(true);
	ReleasedBy(Pusher, ERelease::Pushed);
	ReleaseStack(&Door, Pusher);
}

// 两种持有方式都暂停落地检查，并避免物品把调查员顶起来。
void AUWPhysicsInteractable::GrabbedBy(APawn* User)
{
	ReleaseStack(nullptr, User);
	Holder = User;
	PushDoor.Reset();
	Releaser.Reset();
	GetWorldTimerManager().ClearTimer(ReleaseTimer);
	bSettled = false;
	PreviousUser.Reset();
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

// 释放时检查是否能恢复碰撞，只有主动投掷能触发特殊命中事件。
void AUWPhysicsInteractable::ReleasedBy(APawn* User, ERelease Mode)
{
	Holder.Reset();
	Releaser = User;
	PendingRelease = Mode;
	ReleaseZ = Mesh->GetComponentLocation().Z;
	LastImpact = -1.;
	// 普通放下时保持忽略角色，主动投掷仍可在脱手后命中角色。
	if (Mode == ERelease::Throw || !Definition->bLockWhenSettled) PreviousUser = User;
	Mesh->WakeAllRigidBodies();
	WatchMotion();
	CheckRelease();
}

// 仅在放置或松手后检查物品运动，不给静止物品开常驻 Tick。
void AUWPhysicsInteractable::WatchMotion()
{
	StillSamples = 0;
	GetWorldTimerManager().SetTimer(ReleaseTimer, this, &ThisClass::CheckRelease, .1f, true);
}

// 推门和堆叠共用只读的支撑检测，上移起点以容纳刚体接触误差。
UPrimitiveComponent* AUWPhysicsInteractable::FindSupport() const
{
	const FVector Center = Mesh->GetComponentLocation();
	const FVector Margin = FVector::UpVector * 2.;
	FComponentQueryParams Query(SCENE_QUERY_STAT(ItemSupport), this);
	Query.bIgnoreTouches = true;
	TArray<FHitResult> Hits;
	GetWorld()->ComponentSweepMulti(Hits, Mesh, Center + Margin, Center - Margin, Mesh->GetComponentQuat(), Query);
	for (const auto& Hit : Hits)
	{
		auto* Body = Hit.GetComponent();
		if (Hit.bBlockingHit && Hit.ImpactNormal.Z >= .7 && Body && Body->IsPhysicsCollisionEnabled()) return Body;
	}
	return nullptr;
}

// 拆开支撑关系后逐层恢复模拟，门推时沿用同一扇门的推动状态。
void AUWPhysicsInteractable::ReleaseStack(AUWDoor* Door, APawn* Pusher)
{
	if (Support.IsValid()) Support->SupportedItems.RemoveSwap(this);
	Support.Reset();
	for (const auto& WeakItem : SupportedItems)
	{
		auto* Item = WeakItem.Get();
		if (!Item) continue;
		Item->Support.Reset();
		if (Door)
		{
			Item->BeginDoorPush(*Door, Pusher);
			continue;
		}
		Item->bSettled = false;
		Item->Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Item->Mesh->SetSimulatePhysics(true);
		Item->ReleasedBy(Pusher, ERelease::Free);
		Item->ReleaseStack(nullptr, Pusher);
	}
	SupportedItems.Reset();
}

// 固定刚体但保留实体碰撞，手持物、轻放检测和飞行物都能碰到它。
void AUWPhysicsInteractable::Settle()
{
	if (!bSettled)
	{
		const auto* Ground = FindSupport();
		auto* Base = Ground ? Cast<AUWPhysicsInteractable>(Ground->GetOwner()) : nullptr;
		if (Base && Base->Definition && Base->Definition->bLockWhenSettled)
		{
			if (!Base->bSettled) return;
			Support = Base;
			Base->SupportedItems.AddUnique(this);
		}
	}
	GetWorldTimerManager().ClearTimer(ReleaseTimer);
	PreviousUser.Reset();
	Releaser.Reset();
	PushDoor.Reset();
	bSettled = true;
	Mesh->SetSimulatePhysics(false);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	if (Definition->bBlockPawnWhenSettled) RestoreBlocking();
}

// 避免在角色脚下放置物品时将其卡进碰撞体。
void AUWPhysicsInteractable::RestoreBlocking()
{
	TArray<FOverlapResult> Overlaps;
	Mesh->ComponentOverlapMulti(Overlaps, GetWorld(), Mesh->GetComponentLocation(), Mesh->GetComponentQuat(),
		ECC_Pawn, FComponentQueryParams::DefaultComponentQueryParams, FCollisionObjectQueryParams(ECC_Pawn));
	if (Overlaps.IsEmpty())
	{
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, OriginalPawnResponse);
		return;
	}
	GetWorldTimerManager().SetTimer(ReleaseTimer, this, &ThisClass::RestoreBlocking, .1f, false);
}

// 防止贴墙松手时物品把角色弹开，静止后再被推动也不会重复触发投掷。
void AUWPhysicsInteractable::CheckRelease()
{
	if (!PreviousUser.IsExplicitlyNull())
	{
		auto* Body = PreviousUser.IsValid() ? Cast<UPrimitiveComponent>(PreviousUser->GetRootComponent()) : nullptr;
		if (!Body || !Body->IsCollisionEnabled() || !Mesh->OverlapComponent(Body->GetComponentLocation(),
			Body->GetComponentQuat(), Body->GetCollisionShape()))
		{
			Mesh->SetCollisionResponseToChannel(ECC_Pawn, OriginalPawnResponse);
			PreviousUser.Reset();
		}
	}
	const bool bAsleep = !Mesh->IsAnyRigidBodyAwake();
	if (Definition && Definition->bLockWhenSettled)
	{
		// 连续低速才视为落稳，避免在抛物线顶点或一次弹跳间隙固定。
		const bool bStill = Mesh->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(3.)
			&& Mesh->GetPhysicsAngularVelocityInRadians().SizeSquared() < FMath::Square(.5);
		StillSamples = bStill ? FMath::Min(StillSamples + 1, 3) : 0;
		if (bAsleep || StillSamples >= 3) Settle();
		return;
	}
	if (bAsleep) Releaser.Reset();
	if (PreviousUser.IsExplicitlyNull() && Releaser.IsExplicitlyNull())
	{
		GetWorldTimerManager().ClearTimer(ReleaseTimer);
	}
}

// 限制外物撞击后的横移、上抛和旋转，保留向下的速度。
void AUWPhysicsInteractable::LimitDeflection()
{
	const FVector Velocity = Mesh->GetPhysicsLinearVelocity();
	const float MaxSpeed = PendingRelease == ERelease::Pushed ? Definition->MaxPushSpeed : Definition->MaxDeflectedSpeed;
	FVector Limited = Velocity.GetClampedToMaxSize2D(MaxSpeed);
	Limited.Z = FMath::Min(Limited.Z, double(Definition->MaxDeflectedRiseSpeed));
	if (!Limited.Equals(Velocity)) Mesh->SetPhysicsLinearVelocity(Limited);

	const FVector Spin = Mesh->GetPhysicsAngularVelocityInDegrees();
	if (Spin.SizeSquared() > FMath::Square(Definition->MaxDeflectedSpin))
	{
		Mesh->SetPhysicsAngularVelocityInDegrees(Spin.GetClampedToMaxSize(Definition->MaxDeflectedSpin));
	}
}

// 每次有效撞击都播放音效并按落点上报听觉，特殊命中只结算一次。
void AUWPhysicsInteractable::OnImpact(UPrimitiveComponent* HitComponent, AActor* Other,
	UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!Definition || bSettled || Other == this || Holder.IsValid()) return;
	const bool bReleased = !Releaser.IsExplicitlyNull();
	const bool bDeflected = OtherComponent && (Cast<APawn>(Other)
		|| OtherComponent->IsSimulatingPhysics(Hit.BoneName) || !OtherComponent->GetComponentVelocity().IsNearlyZero());
	if (bReleased && (bDeflected || PendingRelease == ERelease::Pushed)) LimitDeflection();
	if (Other && Other == PushDoor.Get()) return;
	if (Other && Other == Releaser.Get()) return;

	// 用同一刚体从松手到首次着地的实际落差，桌面移走或物品滑落时不会沿用旧的轻放结果。
	const bool bDrop = bReleased && (PendingRelease == ERelease::Drop || PendingRelease == ERelease::Place);
	const bool bLanding = bDrop && !bDeflected && Hit.ImpactNormal.Z >= .7;
	const double Height = bLanding ? ReleaseZ - Mesh->GetComponentLocation().Z : 0.;
	const bool bQuiet = bLanding && PendingRelease == ERelease::Place && FMath::Abs(Height) <= 2.;
	if (bLanding || (bDrop && bDeflected)) PendingRelease = ERelease::Free;

	const float Speed = NormalImpulse.Size() / FMath::Max(.01f, Mesh->GetMass());
	const double Now = GetWorld()->GetTimeSeconds();
	// 沿用撞击音效的间隔，合并同一次接触产生的连续物理回调。
	if ((!bQuiet && Speed < Definition->ImpactThreshold) || Now - LastImpact < .12)
	{
		return;
	}
	LastImpact = Now;
	float Scale = 1.f;
	if (bLanding)
	{
		const float Quiet = Definition->QuietDropHeight;
		const float Full = FMath::Max(Quiet + 1.f, Definition->FullNoiseDropHeight);
		Scale = FMath::GetMappedRangeValueClamped(FVector2f(Quiet, Full), FVector2f(.2f, 1.f), float(Height));
	}
	if (Definition->ImpactSound)
	{
		const float Volume = bLanding ? (bQuiet ? .08f : Scale) : FMath::Clamp(Speed / 500.f, .2f, 1.f);
		UGameplayStatics::PlaySoundAtLocation(this, Definition->ImpactSound, Hit.ImpactPoint,
			Volume * UUWNoiseLibrary::ListenerTransmission(this, Hit.ImpactPoint),
			1.f, 0.f, Definition->Attenuation);
	}
	if (bReleased && !bQuiet && HasAuthority())
	{
		// 推落和倾倒沿用推门者身份过滤自身听觉，投掷与放下仍以物品为声源。
		AActor* Source = this;
		if (PendingRelease == ERelease::Pushed && Releaser.IsValid()) Source = Releaser.Get();
		UUWNoiseLibrary::ReportGameplayNoise(Source, Hit.ImpactPoint, UWGameplayTags::Noise::Interaction::Impact,
			Definition->NoiseLoudness, Definition->NoiseRange * Scale);
		if (PendingRelease == ERelease::Throw)
		{
			// 命中事件只发一次，后续弹跳仍属于本次投掷，直至物品落稳。
			PendingRelease = ERelease::ThrowSpent;
			if (APawn* Thrower = Releaser.Get()) OnThrownImpact(Thrower, Other, Hit);
		}
	}
}
