#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Abilities/UWAnomalyGameplayAbility.h"
#include "UWWatchmanAbility.generated.h"

class UUWWatchmanComponent;
class UAnimMontage;

/** 警告和处决的蓝图分别编排蒙太奇、命中事件与结束路径。 */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWWatchmanAbility : public UUWAnomalyGameplayAbility
{
	GENERATED_BODY()

public:
	// 拒绝没有有效违规记录或目标已离开的攻击。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	// 固定本次动作的目标并取得数据资产中的蒙太奇。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	UAnimMontage* PrepareBaton();

	// 收到敲击动画通知后发出第一次警告。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	void StrikeWarning();

	// 筛选本次扫掠中仍有标记的对象，批量交给通用裁决器。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	EUWAnomalyConflictResult ResolveBatonStrike(const FGameplayEventData& Payload);

protected:
	// 正常结束、动画中断及死亡取消统一解除动作锁定。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	TWeakObjectPtr<UUWWatchmanComponent> Rule;
};
