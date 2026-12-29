#include "Player/UWInvestigatorFootsteps.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Data/UWInvestigatorDefinition.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Player/UWVaultComponent.h"
#include "Sound/SoundBase.h"

// 在动画时间轴上标明落地的左右脚。
FString UUWAnimNotify_InvestigatorFootstep::GetNotifyName_Implementation() const
{
	return bRightFoot ? TEXT("Footstep R") : TEXT("Footstep L");
}

// 仅由调查员的世界网格转发落脚通知。
void UUWAnimNotify_InvestigatorFootstep::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	auto* Player = Mesh ? Cast<AUWInvestigatorCharacter>(Mesh->GetOwner()) : nullptr;
	if (Player && Mesh == Player->GetMesh() && Player->HasActorBegunPlay())
	{
		Player->FindComponentByClass<UUWInvestigatorFootsteps>()->OnFootstep(bRightFoot);
	}
}

// 监听翻越完成和角色着地。
void UUWInvestigatorFootsteps::BeginPlay()
{
	Super::BeginPlay();
	auto* Player = GetOwner<AUWInvestigatorCharacter>();
	Player->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnLanded);
	Player->FindComponentByClass<UUWVaultComponent>()->OnVaultEnded.AddUObject(this, &ThisClass::OnVaultEnded);
}

// 角色离场时解除所有监听。
void UUWInvestigatorFootsteps::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Player = GetOwner<AUWInvestigatorCharacter>())
	{
		Player->LandedDelegate.RemoveDynamic(this, &ThisClass::OnLanded);
		if (auto* Vault = Player->FindComponentByClass<UUWVaultComponent>())
		{
			Vault->OnVaultEnded.RemoveAll(this);
		}
	}
	Super::EndPlay(Reason);
}

// 根据当前步态播放落脚声并上报落脚位置。
void UUWInvestigatorFootsteps::OnFootstep(bool bRightFoot)
{
	auto* Player = GetOwner<AUWInvestigatorCharacter>();
	const auto* Definition = Player->InvestigatorDefinition.Get();
	const auto* Movement = Player->GetCharacterMovement();
	if (!Definition || Player->IsVaulting() || !Movement->IsMovingOnGround()
		|| Player->GetVelocity().SizeSquared2D() < FMath::Square(10.0) || GetWorld()->GetTimeSeconds() < NextStepTime)
	{
		return;
	}

	// 由通知确定时机，仅在触发时取一次脚踝位置供怪异定位。
	static const FName Left(TEXT("foot_l")), Right(TEXT("foot_r"));
	const auto& Floor = Movement->CurrentFloor.HitResult;
	const FVector Foot = Player->GetMesh()->GetSocketLocation(bRightFoot ? Right : Left);
	const FVector Contact = FVector::PointPlaneProject(Foot, Floor.ImpactPoint, Floor.ImpactNormal);
	using namespace UWGameplayTags::Noise::Movement;
	if (Player->bIsCrouched)
	{
		Emit(Definition->CrouchSound, Crouch, Contact);
	}
	else if (Player->IsSprinting())
	{
		Emit(Definition->SprintSound, Sprint, Contact);
	}
	else
	{
		Emit(Definition->WalkSound, Walk, Contact);
	}
}

// 只在翻越完整结束时上报一次翻越声。
void UUWInvestigatorFootsteps::OnVaultEnded(bool bInterrupted)
{
	const auto* Player = GetOwner<AUWInvestigatorCharacter>();
	if (!bInterrupted && Player->InvestigatorDefinition)
	{
		const FVector Feet = Player->GetActorLocation() - FVector::UpVector * Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Emit(Player->InvestigatorDefinition->VaultSound, UWGameplayTags::Noise::Movement::Vault, Feet);
	}
}

// 仅在落地前下坠速度足够大时上报重落地声。
void UUWInvestigatorFootsteps::OnLanded(const FHitResult& Hit)
{
	const auto* Player = GetOwner<AUWInvestigatorCharacter>();
	if (GetWorld()->GetTimeSeconds() >= NextStepTime && Player->InvestigatorDefinition && -Player->GetVelocity().Z >= Player->InvestigatorDefinition->LandingNoiseSpeed)
	{
		Emit(Player->InvestigatorDefinition->LandingSound, UWGameplayTags::Noise::Movement::Landing, Hit.ImpactPoint);
	}
}

// 同时触发独立的本地音效和游戏听觉事件。
void UUWInvestigatorFootsteps::Emit(const FUWMovementSound& Sound, FGameplayTag Tag, FVector Location)
{
	auto* Player = GetOwner<AUWInvestigatorCharacter>();
	if (!Player->IsPlayerControlled() || Player->IsConsumed())
	{
		return;
	}
	NextStepTime = GetWorld()->GetTimeSeconds() + 0.15;
	UUWNoiseLibrary::ReportGameplayNoise(Player, Location, Tag, Sound.Loudness, Sound.Range);
	if (Player->IsLocallyControlled() && Sound.Volume > 0.f && !Sound.Sounds.IsEmpty())
	{
		// 从可用片段中等概率跳过上一声，不让连续两步听起来完全相同。
		const int32 Count = Sound.Sounds.Num();
		const int32 Skip = Count > 1 ? Sound.Sounds.IndexOfByKey(LastClip.Get()) : INDEX_NONE;
		int32 Index = FMath::RandHelper(Count - (Skip != INDEX_NONE ? 1 : 0));
		if (Skip != INDEX_NONE && Index >= Skip)
		{
			++Index;
		}
		if (auto* Clip = Sound.Sounds[Index].Get())
		{
			LastClip = Clip;
			UGameplayStatics::PlaySound2D(this, Clip, Sound.Volume, FMath::FRandRange(0.98f, 1.02f));
		}
	}
}
