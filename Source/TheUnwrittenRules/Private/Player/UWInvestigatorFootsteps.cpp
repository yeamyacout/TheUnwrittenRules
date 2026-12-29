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

// 监听脚部骨骼、翻越完成和角色着地，无需额外 Tick。
void UUWInvestigatorFootsteps::BeginPlay()
{
	Super::BeginPlay();
	auto* Player = GetOwner<AUWInvestigatorCharacter>();
	PoseHandle = Player->GetMesh()->RegisterOnBoneTransformsFinalizedDelegate(
		FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ThisClass::OnPoseFinalized));
	Player->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnLanded);
	Player->FindComponentByClass<UUWVaultComponent>()->OnVaultEnded.AddUObject(this, &ThisClass::OnVaultEnded);
}

// 角色离场时解除所有监听。
void UUWInvestigatorFootsteps::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Player = GetOwner<AUWInvestigatorCharacter>())
	{
		Player->GetMesh()->UnregisterOnBoneTransformsFinalizedDelegate(PoseHandle);
		Player->LandedDelegate.RemoveDynamic(this, &ThisClass::OnLanded);
		if (auto* Vault = Player->FindComponentByClass<UUWVaultComponent>())
		{
			Vault->OnVaultEnded.RemoveAll(this);
		}
	}
	Super::EndPlay(Reason);
}

// 动画与 IK 求值结束后判定本帧是否有脚掌着地。
void UUWInvestigatorFootsteps::OnPoseFinalized()
{
	auto* Player = GetOwner<AUWInvestigatorCharacter>();
	const auto* Definition = Player->InvestigatorDefinition.Get();
	if (!Definition || !Player->IsPlayerControlled() || Player->IsConsumed() || Player->IsVaulting()
		|| !Player->GetCharacterMovement()->IsMovingOnGround() || Player->GetVelocity().SizeSquared2D() < FMath::Square(10.0))
	{
		bFootRaised[0] = bFootRaised[1] = false;
		return;
	}

	static const FName Toes[] = {TEXT("ball_l"), TEXT("ball_r")};
	static const FName Ankles[] = {TEXT("foot_l"), TEXT("foot_r")};
	const auto* Mesh = Player->GetMesh();
	const auto& Floor = Player->GetCharacterMovement()->CurrentFloor.HitResult;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Toe = Mesh->GetSocketLocation(Toes[Side]);
		const FVector Ankle = Mesh->GetSocketLocation(Ankles[Side]);
		const double ToeHeight = FVector::PointPlaneDist(Toe, Floor.ImpactPoint, Floor.ImpactNormal);
		const double AnkleHeight = FVector::PointPlaneDist(Ankle, Floor.ImpactPoint, Floor.ImpactNormal);
		// Manny 抬脚时可能先提踵。摆腿擦地时脚踝仍高，保留标记直到脚真正踩下。
		if (ToeHeight > 9.0 || AnkleHeight > 14.0)
		{
			bFootRaised[Side] = true;
		}
		if (!bFootRaised[Side] || AnkleHeight > 10.25 || ToeHeight > 8.0)
		{
			continue;
		}
		bFootRaised[Side] = false;
		if (GetWorld()->GetTimeSeconds() < NextStepTime)
		{
			continue;
		}

		// 后跟先着地时，脚尖还没完全放平。用接触点在地面上的投影发出同一声脚步。
		const FVector Contact = FVector::PointPlaneProject(ToeHeight > 5.0 ? Ankle : Toe, Floor.ImpactPoint, Floor.ImpactNormal);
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
