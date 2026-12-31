#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"

#include "Animation/AnimInstance.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "Anomalies/Watchman/UWWatchmanEchoZone.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

// 在巡夜人或遗留警棍位置播放空间音效。
void UUWWatchmanComponent::PlayBatonSound(USoundBase* Sound) const
{
	if (Sound)
	{
		const FVector Point = Baton ? Baton->GetComponentLocation() : GetOwner()->GetActorLocation();
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Point,
			UUWNoiseLibrary::ListenerTransmission(GetOwner(), Point), 1.f, 0.f, Definition->Attenuation);
	}
}

// 警告以真实敲响时刻为准，回声独立于目标的警戒时间。
void UUWWatchmanComponent::Knock()
{
	if (!bActing || State != EUWWatchmanState::Alert)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (auto* Record = Records.Find(FocusTarget))
	{
		Record->WarnedAt = Now;
		Record->Expiry = Now + Definition->WarningWindow;
	}
	PlayBatonSound(Definition->KnockSound);
	UUWNoiseLibrary::ReportGameplayNoise(GetOwner(), GetOwner()->GetActorLocation(),
		UWGameplayTags::Noise::Anomaly::Baton, Definition->BatonLoudness, Definition->BatonRange);
	TArray<AActor*> Zones;
	GetOwner()->GetOverlappingActors(Zones, AUWWatchmanEchoZone::StaticClass());
	if (Zones.IsEmpty())
	{
		return;
	}
	if (!Zones.Contains(EchoZone.Get()))
	{
		EchoZone = Cast<AUWWatchmanEchoZone>(Zones[0]);
		EchoCount = 0;
	}
	GetWorld()->GetTimerManager().SetTimer(EchoTimer, this, &ThisClass::ReceiveEcho, Definition->EchoDelay);
}

// 只累计同一区域内不同警告动作的回声，第二次触发永久死亡。
void UUWWatchmanComponent::ReceiveEcho()
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	if (!EchoZone.IsValid() || !Body->IsOverlappingActor(EchoZone.Get()) || Body->AnomalyComponent->IsAnomalyDead())
	{
		return;
	}
	PlayBatonSound(Definition->EchoSound);
	if (++EchoCount >= 2)
	{
		FUWAnomalyConflictResolver::ResolveWeakness(Body, Body);
	}
}

// 离开产生回声的区域后，即使立即返回也需重新累积。
void UUWWatchmanComponent::LeftZone(AActor* Pawn, AActor* Other)
{
	if (Other && Other == EchoZone.Get())
	{
		GetWorld()->GetTimerManager().ClearTimer(EchoTimer);
		EchoZone.Reset();
		EchoCount = 0;
	}
}

// 普通死亡保留原地听觉和警棍，弱点死亡后不再接受唤醒。
void UUWWatchmanComponent::Died(AActor* Killer)
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
	Records.Reset();
	ContactTarget.Reset();
	ImpactLocation.Reset();
	FocusTarget.Reset();
	bActing = false;
	bPermanentlyDead = Killer == Body;
	DeathTime = GetWorld()->GetTimeSeconds();
	BatonRest = Body->GetActorLocation();
	const float HalfHeight = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Ground;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(WatchmanBatonFloor), false, Body);
	if (GetWorld()->LineTraceSingleByChannel(Ground, BatonRest, BatonRest - FVector(0, 0, HalfHeight + 100.f), ECC_Visibility, Query))
	{
		BatonRest = Ground.ImpactPoint;
	}
	else
	{
		BatonRest.Z -= HalfHeight;
	}
	BatonRest.Z += 3.f;
	if (Baton)
	{
		Baton->AttachToComponent(Body->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		Baton->SetWorldLocationAndRotation(BatonRest, FRotator(90.f, Body->GetActorRotation().Yaw, 0.f));
		Baton->SetVisibility(!bPermanentlyDead);
	}
	Body->GetMesh()->SetVisibility(false);
	Body->GetMesh()->SetComponentTickEnabled(false);
	if (bPermanentlyDead)
	{
		Body->DetachFromControllerPendingDestroy();
	}
}

// 复活前让地面上的警棍在原地震动，计时由独立定时器控制。
void UUWWatchmanComponent::TickComponent(float DeltaTime, ELevelTick Type, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, Type, TickFunction);
	if (bReviving && Baton)
	{
		const double Time = GetWorld()->GetTimeSeconds();
		Baton->SetWorldLocation(BatonRest + FVector(0.f, 1.6f * FMath::Sin(Time * 49.), 4.f * FMath::Abs(FMath::Sin(Time * 35.))));
	}
}

// 生成同类的新实例，避免复用旧控制器、死亡标签和已经取消的能力。
void UUWWatchmanComponent::Revive()
{
	auto* Old = GetOwner<AUWAnomalyCharacter>();
	if (!bReviving || bPermanentlyDead || !Old->AnomalyComponent->IsAnomalyDead() || Old->IsActorBeingDestroyed())
	{
		return;
	}
	const FTransform Spawn = Old->GetActorTransform();
	const auto* Capsule = Old->GetCapsuleComponent();
	// 腾出警棍位置后再重生，等待期间保留震动，不将角色挤到墙后。
	if (GetWorld()->OverlapBlockingTestByProfile(Spawn.GetLocation(), Spawn.GetRotation(),
		Capsule->GetCollisionProfileName(), Capsule->GetCollisionShape(), FCollisionQueryParams(SCENE_QUERY_STAT(WatchmanRevive), false, Old)))
	{
		GetWorld()->GetTimerManager().SetTimer(RevivalTimer, this, &ThisClass::Revive, .5f);
		return;
	}
	SetComponentTickEnabled(false);
	bReviving = false;
	auto* Fresh = GetWorld()->SpawnActorDeferred<AUWAnomalyCharacter>(Old->GetClass(), Spawn, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Fresh)
	{
		return;
	}
	Fresh->AnomalyDefinition = Definition;
	Fresh->FinishSpawning(Spawn);
	auto* Rule = FindWatchman(Fresh);
	if (!Rule || !Fresh->AnomalyComponent->IsAnomalyReady())
	{
		if (IsValid(Fresh))
		{
			Fresh->Destroy();
		}
		UE_LOG(LogTemp, Error, TEXT("%s: cannot restore patrol after revival."), *GetPathName());
		return;
	}
	Rule->PatrolRoute = PatrolRoute;
	Rule->Cursor = Cursor;
	Old->Destroy();
}
