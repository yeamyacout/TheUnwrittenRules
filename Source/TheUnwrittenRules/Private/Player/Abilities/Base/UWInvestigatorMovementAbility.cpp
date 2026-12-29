#include "Player/Abilities/Base/UWInvestigatorMovementAbility.h"

#include "Player/UWInvestigatorCharacter.h"

// 禁止已经激活的移动能力因重复输入而重新开始。
UUWInvestigatorMovementAbility::UUWInvestigatorMovementAbility()
{
	bRetriggerInstancedAbility = false;
}

// 松开按键时结束按住型动作。
void UUWInvestigatorMovementAbility::InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo)
{
	if (bEndOnInputRelease && IsActive())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
	}
}

// 提交能力并请求具体动作，启动失败时立即结束。
void UUWInvestigatorMovementAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	auto* Player = GetInvestigator();
	if (!Player || Player->IsConsumed() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	if (!IsActive())
	{
		return;
	}

	// 启动过程中也可能同步取消，先标记以便回收已启动的移动状态。
	bActionStarted = true;
	if (!StartAction(Player) && IsActive())
	{
		bActionStarted = false;
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	// 原生动作已提交，蓝图可在 ActivateAbility 里追加表现，无需再次提交。
	if (IsActive() && (bHasBlueprintActivate || (bHasBlueprintActivateFromEvent && TriggerEventData)))
	{
		Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	}
}

// 同时覆盖主动结束和其他效果触发的取消。
void UUWInvestigatorMovementAbility::EndAbility(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bActionStarted && IsEndAbilityValid(Handle, ActorInfo))
	{
		bActionStarted = false;
		if (auto* Player = GetInvestigator())
		{
			StopAction(Player);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// 未实现具体动作时安全结束，避免蓝图子类调用纯虚函数。
bool UUWInvestigatorMovementAbility::StartAction_Implementation(AUWInvestigatorCharacter* Player)
{
	return false;
}

// 无额外状态的移动能力无需清理。
void UUWInvestigatorMovementAbility::StopAction_Implementation(AUWInvestigatorCharacter* Player)
{
}
