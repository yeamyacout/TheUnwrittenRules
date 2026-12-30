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
	// 再次按下交互键时正常放下物体。
	virtual void InputPressed(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;
	// 长按交互提前松键时取消，切换式持物不受影响。
	virtual void InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;
	// 正常完成或被取消时统一收回物理约束和目标状态。
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	// 将组件的结束请求转交给 GAS。
	void StopInteraction(bool bCancelled);
};
