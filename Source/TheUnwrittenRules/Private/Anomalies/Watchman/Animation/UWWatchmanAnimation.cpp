#include "Anomalies/Watchman/Animation/UWWatchmanAnimation.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"

// 使用实际水平速度驱动现有全身走跑混合空间。
void UUWWatchmanAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const APawn* Body = TryGetPawnOwner();
	const float Speed = Body ? Body->GetVelocity().Size2D() : 0.f;
	// 慢速巡逻保留完整支撑步幅，用播放速率匹配移动速度。
	constexpr float WalkClipSpeed = 240.f;
	constexpr float RunClipSpeed = 470.f;
	const bool bMoving = Speed > 3.f;
	const bool bRunning = Speed > (WalkClipSpeed + RunClipSpeed) * .5f;
	const float Desired = bMoving ? (bRunning ? 2.f : 1.f) : 0.f;
	Gait = FMath::FInterpConstantTo(Gait, Desired, DeltaSeconds, 8.f);
	LocomotionRate = bMoving ? Speed / (bRunning ? RunClipSpeed : WalkClipSpeed) : 1.f;
}

// 将走跑动画的落脚通知传给当前巡夜人实例。
void UUWAnimNotify_WatchmanFootstep::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (auto* Instance = Mesh ? Cast<UUWWatchmanAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		Instance->PlayFootstep(bRunning, bRightFoot);
	}
}

// 只在本地播放落脚声，避免把脚步当成敲棍或违规事件传给听觉系统。
void UUWWatchmanAnimInstance::PlayFootstep(bool bRunning, bool bRightFoot)
{
	const auto* Body = Cast<AUWAnomalyCharacter>(TryGetPawnOwner());
	if (!Body || Body->GetNetMode() == NM_DedicatedServer || !Body->GetWorld()->IsGameWorld()
		|| Body->AnomalyComponent->IsAnomalyDead() || !Body->GetCharacterMovement()->IsMovingOnGround()
		|| Body->GetVelocity().SizeSquared2D() <= FMath::Square(3.0) || IsAnyMontagePlaying())
	{
		return;
	}
	const auto* Data = Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition);
	if (!Data || !Data->FootstepAttenuation)
	{
		return;
	}
	const auto& Clips = bRunning ? Data->RunFootsteps : Data->WalkFootsteps;
	const float Volume = bRunning ? Data->RunVolume : Data->WalkVolume;
	if (Clips.IsEmpty() || Volume <= 0.f)
	{
		return;
	}
	const bool bSkipLast = Clips.Num() > 1 && Clips.IsValidIndex(LastStepIndex);
	int32 Index = FMath::RandHelper(Clips.Num() - (bSkipLast ? 1 : 0));
	if (bSkipLast && Index >= LastStepIndex)
	{
		++Index;
	}
	if (USoundBase* Sound = Clips[Index].Get())
	{
		LastStepIndex = Index;
		static const FName Left(TEXT("foot_l")), Right(TEXT("foot_r"));
		const FVector Point = GetSkelMeshComponent()->GetSocketLocation(bRightFoot ? Right : Left);
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Point,
			Volume * UUWNoiseLibrary::ListenerTransmission(Body, Point), FMath::FRandRange(.975f, 1.025f), 0.f, Data->FootstepAttenuation);
	}
}

// 将蒙太奇中美术指定的敲击帧发给当前 GAS 能力。
void UUWAnimNotify_WatchmanBaton::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	AActor* Body = Mesh ? Mesh->GetOwner() : nullptr;
	if (Body && Body->HasAuthority() && Body->GetWorld()->IsGameWorld())
	{
		FGameplayEventData Event;
		Event.Instigator = Body;
		Event.EventTag = UWGameplayTags::Event::Watchman::BatonImpact;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Body, Event.EventTag, Event);
	}
}
