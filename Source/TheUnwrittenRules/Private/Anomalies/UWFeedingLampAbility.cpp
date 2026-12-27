#include "Anomalies/UWFeedingLampAbility.h"

#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Anomalies/UWFeedingLamp.h"
#include "NativeGameplayTags.h"

namespace UW::Lamp
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Cycle, "Ability.Anomaly.FeedingLamp");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Busy, "State.Anomaly.FeedingLamp.Active");
}

UUWFeedingLampAbility::UUWFeedingLampAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	bRetriggerInstancedAbility = false;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(UW::Lamp::Cycle));
	ActivationOwnedTags.AddTag(UW::Lamp::Busy);
	ActivationBlockedTags.AddTag(UW::Lamp::Busy);
}

void UUWFeedingLampAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const uint32 Serial = ++ActivationSerial;
	auto* Lamp = Cast<AUWFeedingLamp>(GetAvatarActorFromActorInfo());
	if (!IsValid(Lamp) || Lamp->bEndingPlay || Lamp->Phase != EUWLampPhase::Lit
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		if (IsActive() && Serial == ActivationSerial)
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		}
		return;
	}
	// Commit and phase delegates can cancel the ability synchronously.
	if (!IsActive() || Serial != ActivationSerial || !IsValid(Lamp) || Lamp->bEndingPlay)
	{
		return;
	}
	const float Seconds = FMath::Max(.5f, WarningSeconds);
	auto* Wait = UAbilityTask_WaitDelay::WaitDelay(this, Seconds);
	Wait->OnFinish.AddDynamic(this, &ThisClass::CutPower);
	Wait->ReadyForActivation();
	Lamp->StartWarning(Seconds);
}

void UUWFeedingLampAbility::CutPower()
{
	auto* Lamp = Cast<AUWFeedingLamp>(GetAvatarActorFromActorInfo());
	if (!IsValid(Lamp) || Lamp->bEndingPlay || Lamp->Phase != EUWLampPhase::Warning)
	{
		FinishCycle();
		return;
	}
	auto* Wait = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(.1f, BlackoutSeconds));
	Wait->OnFinish.AddDynamic(this, &ThisClass::FinishCycle);
	Wait->ReadyForActivation();
	Lamp->Blackout();
}

void UUWFeedingLampAbility::FinishCycle()
{
	EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), false, false);
}

void UUWFeedingLampAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	const uint32 Serial = ActivationSerial;
	const bool bEndingNow = ScopeLockCount == 0 && IsEndAbilityValid(Handle, ActorInfo);
	auto* Lamp = ActorInfo ? Cast<AUWFeedingLamp>(ActorInfo->AvatarActor.Get()) : nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (bEndingNow && !IsActive() && Serial == ActivationSerial && IsValid(Lamp) && !Lamp->bEndingPlay)
	{
		Lamp->Relight();
	}
}
