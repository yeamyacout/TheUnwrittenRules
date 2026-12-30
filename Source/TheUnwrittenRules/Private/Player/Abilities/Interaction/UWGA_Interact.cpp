#include "Player/Abilities/Interaction/UWGA_Interact.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"

// 声明交互能力的标签和互斥条件。
UUWGA_Interact::UUWGA_Interact()
{
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Interact));
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Investigator::Interacting);
}

// 提交能力并启动交互。
void UUWGA_Interact::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	auto* Player = GetInvestigator();
	if (!Player || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	auto* Interaction = Player->InteractionComponent.Get();
	Interaction->OnStopRequested.BindUObject(this, &ThisClass::StopInteraction);
	if (!Interaction->StartInteraction() && IsActive()) StopInteraction(true);
}

// 第二次按下交互键只允许结束已经建立的抓取。
void UUWGA_Interact::InputPressed(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo)
{
	if (GetInvestigator()->InteractionComponent->GetHeldItem()) StopInteraction(false);
}

// 松开交互键只取消未完成的长按操作。
void UUWGA_Interact::InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo)
{
	if (!GetInvestigator()->InteractionComponent->GetHeldItem()) StopInteraction(true);
}

// 根据操作结果选择正常结束或取消。
void UUWGA_Interact::StopInteraction(bool bCancelled)
{
	if (bCancelled) K2_CancelAbility();
	else K2_EndAbility();
}

// 在能力退出前归还物品，覆盖死亡和失去控制的取消路径。
void UUWGA_Interact::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsActive() && GetInvestigator())
	{
		GetInvestigator()->InteractionComponent->FinishInteraction(bWasCancelled);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
