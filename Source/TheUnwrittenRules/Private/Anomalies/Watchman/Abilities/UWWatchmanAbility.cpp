#include "Anomalies/Watchman/Abilities/UWWatchmanAbility.h"

#include "Animation/AnimMontage.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "GameplayTags/UWGameplayTags.h"

namespace UWWatchmanActions = UWGameplayTags::Ability::Anomaly::Watchman;

// 拒绝没有有效违规记录或目标已离开的攻击。
bool UUWWatchmanAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	auto* Component = ActorInfo && ActorInfo->AvatarActor.IsValid()
		? ActorInfo->AvatarActor->FindComponentByClass<UUWWatchmanComponent>() : nullptr;
	return Component && Component->CanStart(GetAssetTags().HasTagExact(UWWatchmanActions::Execute))
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

// 固定本次动作的目标并取得数据资产中的蒙太奇。
UAnimMontage* UUWWatchmanAbility::PrepareBaton()
{
	if (!IsActive() || Rule.IsValid())
	{
		return nullptr;
	}
	Rule = GetAvatarActorFromActorInfo()->FindComponentByClass<UUWWatchmanComponent>();
	bImpacted = false;
	return Rule.IsValid() ? Rule->BeginAction(GetAssetTags().HasTagExact(UWWatchmanActions::Execute)) : nullptr;
}

// 同一动作只允许一个警告通知生效。
void UUWWatchmanAbility::StrikeWarning()
{
	if (IsActive() && Rule.IsValid() && !bImpacted && GetAssetTags().HasTagExact(UWWatchmanActions::Warn))
	{
		bImpacted = true;
		Rule->Knock();
	}
}

// 命中时重新核对距离和遮挡，随后交给通用裁决器。
EUWAnomalyConflictResult UUWWatchmanAbility::ResolveBatonStrike()
{
	if (IsActive() && Rule.IsValid() && !bImpacted && GetAssetTags().HasTagExact(UWWatchmanActions::Execute))
	{
		bImpacted = true;
		if (AActor* Target = Rule->ConsumeStrikeTarget())
		{
			TArray<AActor*> Killed;
			return ExecuteAnomalyKill({ Target }, Killed);
		}
	}
	return EUWAnomalyConflictResult::Invalid;
}

// 正常结束、动画中断及死亡取消统一解除动作锁定。
void UUWWatchmanAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (!IsActive() && Rule.IsValid())
	{
		auto* Component = Rule.Get();
		Rule.Reset();
		Component->FinishAction();
	}
}
