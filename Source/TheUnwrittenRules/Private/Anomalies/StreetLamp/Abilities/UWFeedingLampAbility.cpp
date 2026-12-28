#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"

#include "Anomalies/StreetLamp/UWFeedingLamp.h"
#include "GameplayTags/UWGameplayTags.h"

UUWFeedingLampAbility::UUWFeedingLampAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	bRetriggerInstancedAbility = false;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Anomaly::FeedingLamp));
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Anomaly::FeedingLamp::Active);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Anomaly::FeedingLamp::Active);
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
