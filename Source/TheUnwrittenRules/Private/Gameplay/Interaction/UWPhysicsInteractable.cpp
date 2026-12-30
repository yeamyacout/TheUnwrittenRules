#include "Gameplay/Interaction/UWPhysicsInteractable.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"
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

// 固定在地上的物品仍可被准心选中。
FUWInteractionOption AUWPhysicsInteractable::QueryInteraction_Implementation(APawn* User) const
{
	FUWInteractionOption Option;
	if (Definition && !Holder.IsValid() && (bSettled || Mesh->IsSimulatingPhysics()))
	{
		Option.Prompt = NSLOCTEXT("UWInteraction", "PickUp", "拿起");
	}
	return Option;
}

// 建立物理手柄前恢复模拟，抓取失败则恢复原来的固定状态。
bool AUWPhysicsInteractable::BeginInteraction_Implementation(APawn* User)
{
	auto* Interaction = User ? User->FindComponentByClass<UUWInteractionComponent>() : nullptr;
	if (!Interaction || !Definition || Holder.IsValid()) return false;
	if (!bSettled || Definition->CarryMode == EUWCarryMode::AttachToHand) return Interaction->StartCarry(this);

	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetSimulatePhysics(true);
	if (Interaction->StartCarry(this)) return true;
	Settle();
	return false;
}

// 两种持有方式都暂停落地检查，并避免物品把调查员顶起来。
void AUWPhysicsInteractable::GrabbedBy(APawn* User)
{
	Holder = User;
	Releaser.Reset();
	GetWorldTimerManager().ClearTimer(ReleaseTimer);
	bSettled = false;
	PreviousUser.Reset();
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

// 释放时检查是否能恢复碰撞，只有主动投掷能触发特殊命中事件。
void AUWPhysicsInteractable::ReleasedBy(APawn* User, bool bThrown)
{
	Holder.Reset();
	Releaser = User;
	bThrowImpactPending = bThrown;
	LastImpact = -1.;
	// 普通放下时保持忽略角色，主动投掷仍可在脱手后命中角色。
	if (bThrown || !Definition->bLockWhenSettled) PreviousUser = User;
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

// 停止模拟后保留交互射线查询，并按物品配置恢复角色阻挡。
void AUWPhysicsInteractable::Settle()
{
	GetWorldTimerManager().ClearTimer(ReleaseTimer);
	PreviousUser.Reset();
	Releaser.Reset();
	bSettled = true;
	Mesh->SetSimulatePhysics(false);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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
		StillSamples = bStill ? StillSamples + 1 : 0;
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
	FVector Limited = Velocity.GetClampedToMaxSize2D(Definition->MaxDeflectedSpeed);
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
	if (bReleased && OtherComponent && (Cast<APawn>(Other)
		|| OtherComponent->IsSimulatingPhysics(Hit.BoneName) || !OtherComponent->GetComponentVelocity().IsNearlyZero()))
	{
		LimitDeflection();
	}
	if (Other && Other == Releaser.Get()) return;
	const float Speed = NormalImpulse.Size() / FMath::Max(.01f, Mesh->GetMass());
	const double Now = GetWorld()->GetTimeSeconds();
	// 沿用撞击音效的间隔，合并同一次接触产生的连续物理回调。
	if (Speed < Definition->ImpactThreshold || Now - LastImpact < .12)
	{
		return;
	}
	LastImpact = Now;
	if (Definition->ImpactSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Definition->ImpactSound, Hit.ImpactPoint,
			FMath::Clamp(Speed / 500.f, .2f, 1.f), 1.f, 0.f, Definition->Attenuation);
	}
	if (bReleased && HasAuthority())
	{
		// 物品始终是声源，保持释放记录直到落稳或再次拿起。
		UUWNoiseLibrary::ReportGameplayNoise(this, Hit.ImpactPoint, UWGameplayTags::Noise::Interaction::Impact,
			Definition->NoiseLoudness, Definition->NoiseRange);
		if (bThrowImpactPending)
		{
			bThrowImpactPending = false;
			if (APawn* Thrower = Releaser.Get()) OnThrownImpact(Thrower, Other, Hit);
		}
	}
}
