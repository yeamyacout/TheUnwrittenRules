#include "Anomalies/UWFeedingLampAbility.h"

#include "Anomalies/UWFeedingLamp.h"
#include "NativeGameplayTags.h"

namespace UW::Lamp
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Relight, "Event.Anomaly.FeedingLamp.Relight");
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

bool UUWFeedingLampAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Lamp = ActorInfo ? UUWFeedingLamp::FindLamp(ActorInfo->AvatarActor.Get()) : nullptr;
	return Lamp && Lamp->Phase == EUWLampPhase::Lit
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

UUWFeedingLamp* UUWFeedingLampAbility::GetLamp() const
{
	return UUWFeedingLamp::FindLamp(GetAvatarActorFromActorInfo());
}
