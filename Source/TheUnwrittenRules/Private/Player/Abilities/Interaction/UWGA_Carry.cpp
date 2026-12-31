#include "Player/Abilities/Interaction/UWGA_Carry.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"

// 持物只由拾取操作启动，不占用交互输入。
UUWGA_Carry::UUWGA_Carry()
{
	SetAssetTags(FGameplayTagContainer(UWGameplayTags::Ability::Investigator::Carry));
	ActivationBlockedTags.AddTag(UWGameplayTags::State::Investigator::Vaulting);
	ActivationRequiredTags.AddTag(UWGameplayTags::State::Investigator::Interacting);
	ActivationOwnedTags.AddTag(UWGameplayTags::State::Investigator::Holding);
}

// 成功抓取后由持物能力负责松手与中断。
void UUWGA_Carry::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	auto* Player = GetInvestigator();
	if (!Player || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	auto* Interaction = Player->InteractionComponent.Get();
	if (!Interaction->StartCarry())
	{
		StopCarry(true);
		return;
	}
	Interaction->OnCarryStopRequested.BindUObject(this, &ThisClass::StopCarry);
}

// 根据操作结果选择正常结束或取消。
void UUWGA_Carry::StopCarry(bool bCancelled)
{
	if (bCancelled) K2_CancelAbility();
	else K2_EndAbility();
}

// 放下、投掷或能力被取消时只清理持物状态。
void UUWGA_Carry::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsActive() && GetInvestigator())
	{
		GetInvestigator()->InteractionComponent->ReleaseItem(bWasCancelled);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
