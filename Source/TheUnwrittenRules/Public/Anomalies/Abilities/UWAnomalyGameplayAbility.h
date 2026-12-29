#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Anomalies/Types/UWAnomalyConflictTypes.h"
#include "UWAnomalyGameplayAbility.generated.h"

class UUWAnomalyComponent;

/** 子类在蓝图中实现杀人规律，条件满足后一次提交全部目标。 */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWAnomalyGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	// 为每个怪异创建独立能力实例，并禁止死亡后重新启动。
	UUWAnomalyGameplayAbility();

	// 获取当前怪异的共享组件。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	UUWAnomalyComponent* GetAnomalyComponent() const;

	// 读取当前能力所属怪异的实时等级。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetAnomalyLevel() const;

	// 判断指定对象能否参与本次冲突。
	UFUNCTION(BlueprintPure, Category="Anomaly|Conflict")
	bool IsValidAnomalyTarget(AActor* Candidate) const;

	// 统一提交本次杀人规律命中的所有目标。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Anomaly|Conflict")
	EUWAnomalyConflictResult ExecuteAnomalyKill(const TArray<AActor*>& Targets, TArray<AActor*>& KilledTargets);
};
