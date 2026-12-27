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

AUWFeedingLamp* UUWFeedingLampAbility::GetLamp() const
{
	return Cast<AUWFeedingLamp>(GetAvatarActorFromActorInfo());
}
