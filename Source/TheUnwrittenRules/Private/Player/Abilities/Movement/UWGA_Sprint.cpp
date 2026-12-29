#include "Player/Abilities/Movement/UWGA_Sprint.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"

// 配置冲刺状态，力竭、蹲伏、翻越或被禁止冲刺时均不可激活。
UUWGA_Sprint::UUWGA_Sprint()
{
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Sprint));
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Investigator::Sprinting);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Exhausted);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Crouching);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::BlockSprint);
}

// 只有实际在地面移动时才切换到冲刺速度。
bool UUWGA_Sprint::StartAction_Implementation(AUWInvestigatorCharacter* Player)
{
	if (!Player->CanSprintNow())
	{
		return false;
	}
	Player->ApplyMovementSpeed(true);
	return true;
}

// 结束时使用当前属性值恢复步行速度。
void UUWGA_Sprint::StopAction_Implementation(AUWInvestigatorCharacter* Player)
{
	Player->ApplyMovementSpeed(false);
}
