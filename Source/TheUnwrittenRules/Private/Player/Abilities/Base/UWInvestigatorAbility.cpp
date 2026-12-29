#include "Player/Abilities/Base/UWInvestigatorAbility.h"

#include "AbilitySystemComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"

// 每名调查员独立持有能力实例，死亡后禁止激活。
UUWInvestigatorAbility::UUWInvestigatorAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Dead);
}

// 从当前能力的 Avatar 获取调查员，不缓存跨重生的角色指针。
AUWInvestigatorCharacter* UUWInvestigatorAbility::GetInvestigator() const
{
	return CurrentActorInfo ? Cast<AUWInvestigatorCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
}

// 激活前使用传入的角色信息，避免依赖尚未激活的能力实例。
bool UUWInvestigatorAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Player = ActorInfo ? Cast<AUWInvestigatorCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return IsValid(Player) && !Player->IsConsumed()
		&& ActorInfo->AbilitySystemComponent.Get() == Player->GetAbilitySystemComponent()
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}
