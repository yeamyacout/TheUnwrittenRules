#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorAbility.h"
#include "UWInvestigatorMovementAbility.generated.h"

/** 统一处理移动能力的提交、动作启动和结束清理。 */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorMovementAbility : public UUWInvestigatorAbility
{
	GENERATED_BODY()

public:
	// 避免同一移动动作在执行期间重复启动。
	UUWInvestigatorMovementAbility();

protected:
	/** 按住型动作松键时结束，翻越等动作由自身决定结束时机。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement")
	bool bEndOnInputRelease = true;

	// 松开按键时结束按住型动作。
	virtual void InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) override;

	// 提交能力并启动具体动作，启动失败时结束能力。
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 在动作结束或被取消时统一收尾。
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 启动具体移动动作，返回是否成功。
	UFUNCTION(BlueprintNativeEvent, Category="Investigator|Movement")
	bool StartAction(AUWInvestigatorCharacter* Player);
	// 未实现动作的子类默认拒绝启动。
	virtual bool StartAction_Implementation(AUWInvestigatorCharacter* Player);

	// 结束本次动作并恢复移动状态。
	UFUNCTION(BlueprintNativeEvent, Category="Investigator|Movement")
	void StopAction(AUWInvestigatorCharacter* Player);
	// 默认无需清理，由具体动作按需覆盖。
	virtual void StopAction_Implementation(AUWInvestigatorCharacter* Player);

private:
	bool bActionStarted = false;
};
