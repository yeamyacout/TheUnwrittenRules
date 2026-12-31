#include "Player/Abilities/Movement/UWGA_Vault.h"

#include "AbilitySystemComponent.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Player/UWVaultComponent.h"

// 翻越期间持有状态标签，阻止其他移动能力抢占。
UUWGA_Vault::UUWGA_Vault()
{
	bEndOnInputRelease = false;
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Vault));
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Crouching);
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::BlockVault);
}

// 路径检查通过后才打断冲刺，翻越持续时间由组件掌握。
bool UUWGA_Vault::StartAction_Implementation(AUWInvestigatorCharacter* Player)
{
	if (!Player->VaultComponent->TryVault(Player->VaultReach, Player->VaultHeight, Player->VaultDepth, Player->VaultDuration))
	{
		return false;
	}
	// 成功起跳才打断交互，翻越探测失败时保留手中的物品。
	FGameplayTagContainer Interactions(UWGameplayTags::Ability::Investigator::Interact.GetTag());
	Interactions.AddTag(UWGameplayTags::Ability::Investigator::Carry);
	Player->Abilities->CancelAbilities(&Interactions);
	Player->VaultComponent->OnVaultEnded.AddUObject(this, &ThisClass::OnVaultEnded);
	FUWGrantedHandles::CancelIfActive(*Player->Abilities, Player->SprintHandle);
	return true;
}

// 先解除回调，避免取消翻越时重复结束能力。
void UUWGA_Vault::StopAction_Implementation(AUWInvestigatorCharacter* Player)
{
	if (Player->VaultComponent->OnVaultEnded.IsBoundToObject(this))
	{
		Player->VaultComponent->OnVaultEnded.RemoveAll(this);
		Player->VaultComponent->CancelVault();
	}
}

// 把落地或被动态障碍打断的结果回传给 GAS。
void UUWGA_Vault::OnVaultEnded(bool bInterrupted)
{
	if (bInterrupted)
	{
		K2_CancelAbility();
	}
	else
	{
		K2_EndAbility();
	}
}
