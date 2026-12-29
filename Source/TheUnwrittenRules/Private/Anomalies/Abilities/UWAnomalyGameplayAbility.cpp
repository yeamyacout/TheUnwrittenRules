#include "Anomalies/Abilities/UWAnomalyGameplayAbility.h"

#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"
#include "GameplayTags/UWGameplayTags.h"

// 为每个怪异创建独立能力实例，并禁止死亡后重新启动。
UUWAnomalyGameplayAbility::UUWAnomalyGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Anomaly::Dead);
}

// 获取当前怪异的共享组件。
UUWAnomalyComponent* UUWAnomalyGameplayAbility::GetAnomalyComponent() const
{
	const auto* Actor = CurrentActorInfo ? CurrentActorInfo->AvatarActor.Get() : nullptr;
	return Actor ? Actor->FindComponentByClass<UUWAnomalyComponent>() : nullptr;
}

// 读取当前能力所属怪异的实时等级。
float UUWAnomalyGameplayAbility::GetAnomalyLevel() const
{
	const auto* Component = GetAnomalyComponent();
	return Component ? Component->GetAnomalyLevel() : 0.f;
}

// 判断指定对象能否参与本次冲突。
bool UUWAnomalyGameplayAbility::IsValidAnomalyTarget(AActor* Candidate) const
{
	return CurrentActorInfo && FUWAnomalyConflictResolver::IsValidTarget(CurrentActorInfo->AvatarActor.Get(), Candidate);
}

// 统一提交本次杀人规律命中的所有目标。
EUWAnomalyConflictResult UUWAnomalyGameplayAbility::ExecuteAnomalyKill(const TArray<AActor*>& Targets, TArray<AActor*>& KilledTargets)
{
	auto Outcome = IsActive() ? FUWAnomalyConflictResolver::Resolve(GetAvatarActorFromActorInfo(), Targets)
		: FUWAnomalyConflictOutcome{};
	KilledTargets = MoveTemp(Outcome.KilledTargets);
	return Outcome.Result;
}
