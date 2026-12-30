#include "Anomalies/Watchman/Abilities/UWWatchmanAbility.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "GameplayTags/UWGameplayTags.h"

namespace UWWatchmanActions = UWGameplayTags::Ability::Anomaly::Watchman;

// 按实际接触或听觉记录检查目标能否触发本次动作。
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
	return Rule.IsValid() ? Rule->BeginAction(GetAssetTags().HasTagExact(UWWatchmanActions::Execute)) : nullptr;
}

// 由警告蓝图的一次性监听接收敲击通知。
void UUWWatchmanAbility::StrikeWarning()
{
	if (IsActive() && Rule.IsValid() && GetAssetTags().HasTagExact(UWWatchmanActions::Warn))
	{
		Rule->Knock();
	}
}

// 用警棍实际命中的对象做裁决，每个目标独立核对攻击资格。
EUWAnomalyConflictResult UUWWatchmanAbility::ResolveBatonStrike(const FGameplayEventData& Payload)
{
	if (!IsActive() || !Rule.IsValid() || !GetAssetTags().HasTagExact(UWWatchmanActions::Execute))
	{
		return EUWAnomalyConflictResult::Invalid;
	}
	TArray<AActor*> Targets = UAbilitySystemBlueprintLibrary::GetActorsFromTargetData(Payload.TargetData, 0);
	Targets.RemoveAll([this](AActor* Target) { return !Rule->ConsumeStrikeTarget(Target); });
	TArray<AActor*> Killed;
	return Targets.IsEmpty() ? EUWAnomalyConflictResult::Invalid : ExecuteAnomalyKill(Targets, Killed);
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
