#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorAbility.h"
#include "UWGA_Interact.generated.h"

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWGA_Interact : public UUWInvestigatorAbility
{
	GENERATED_BODY()

public:
	// 声明交互能力的标签和互斥条件。
	UUWGA_Interact();

protected:
	// 提交能力并启动交互。
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 让组件根据本次交互方式处理松键。
	virtual void InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;
	// 结束本次操作，保持独立的持物状态。
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	// 将组件的结束请求转交给 GAS。
	void StopInteraction(bool bCancelled);
};
