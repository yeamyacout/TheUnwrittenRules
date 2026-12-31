#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorAbility.h"
#include "UWGA_Carry.generated.h"

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWGA_Carry : public UUWInvestigatorAbility
{
	GENERATED_BODY()

public:
	// 声明持物期间生效的状态和激活条件。
	UUWGA_Carry();

protected:
	// 抓取拾取操作选中的物品。
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 释放物品并撤销移动限制。
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	// 将组件的结束请求转交给 GAS。
	void StopCarry(bool bCancelled);
};
