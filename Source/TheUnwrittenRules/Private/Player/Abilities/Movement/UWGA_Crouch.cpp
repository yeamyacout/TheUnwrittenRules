#include "Player/Abilities/Movement/UWGA_Crouch.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"

// 蹲伏优先于冲刺，翻越期间不可蹲伏。
UUWGA_Crouch::UUWGA_Crouch()
{
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Crouch));
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::BlockCrouch);
	CancelAbilitiesWithTag.AddTag(UWGameplayTags::Ability::Investigator::Sprint);
}

// 被低矮天花板挡住时重新按下蹲伏键，继续保持蹲伏。
bool UUWGA_Crouch::StartAction_Implementation(AUWInvestigatorCharacter* Player)
{
	if (Player->bIsCrouched)
	{
		Player->GetCharacterMovement()->bWantsToCrouch = true;
	}
	else
	{
		Player->Crouch();
	}
	return Player->GetCharacterMovement()->bWantsToCrouch;
}

// 只请求起身，实际站起由移动组件判断。
void UUWGA_Crouch::StopAction_Implementation(AUWInvestigatorCharacter* Player)
{
	Player->UnCrouch();
}
