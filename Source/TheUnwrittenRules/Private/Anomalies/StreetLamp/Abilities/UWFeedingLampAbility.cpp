#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"

#include "Anomalies/StreetLamp/UWFeedingLamp.h"
#include "GameplayTags/UWGameplayTags.h"

// 配置吞噬能力的实例策略和防止重复激活的标签。
UUWFeedingLampAbility::UUWFeedingLampAbility()
{
	bRetriggerInstancedAbility = false;
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Anomaly::FeedingLamp));
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Anomaly::FeedingLamp::Active);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Anomaly::FeedingLamp::Active);
}

// 检查路灯是否常亮并满足能力激活条件。
bool UUWFeedingLampAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Lamp = ActorInfo ? UUWFeedingLamp::FindLamp(ActorInfo->AvatarActor.Get()) : nullptr;
	return Lamp && Lamp->Phase == EUWLampPhase::Lit
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

// 从能力当前作用的角色上查找路灯组件。
UUWFeedingLamp* UUWFeedingLampAbility::GetLamp() const
{
	return UUWFeedingLamp::FindLamp(GetAvatarActorFromActorInfo());
}

// 每轮只裁决一次，路灯被反杀后不再启动复亮计时。
bool UUWFeedingLampAbility::ResolveLightPool(const TArray<AActor*>& Targets, int32 ExpectedCycle,
	EUWAnomalyConflictResult& Result)
{
	Result = EUWAnomalyConflictResult::Invalid;
	auto* Lamp = GetLamp();
	if (!IsActive() || !IsValid(Lamp) || !Lamp->ClaimBlackout(ExpectedCycle))
	{
		return false;
	}
	TArray<AActor*> KilledTargets;
	Result = ExecuteAnomalyKill(Targets, KilledTargets);
	return IsActive() && IsValid(Lamp) && Lamp->Phase == EUWLampPhase::Blackout && Lamp->CycleNumber == ExpectedCycle;
}
