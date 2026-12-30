#include "Player/Abilities/Interaction/UWGA_Throw.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"

// 声明投掷能力的标签和互斥条件。
UUWGA_Throw::UUWGA_Throw()
{
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Throw));
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationRequiredTags.AddTag(UWGameplayTags::State::Investigator::Holding);
}

// 提交能力并启动投掷。
void UUWGA_Throw::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	auto* Player = GetInvestigator();
	const bool bThrown = Player && CommitAbility(Handle, ActorInfo, ActivationInfo)
		&& Player->InteractionComponent->ThrowHeldItem();
	EndAbility(Handle, ActorInfo, ActivationInfo, false, !bThrown);
}
