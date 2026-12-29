#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "UWInvestigatorAbility.generated.h"

class AUWInvestigatorCharacter;

/** 调查员能力共用的角色访问和激活条件。 */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	// 配置调查员能力的实例策略、执行端和死亡限制。
	UUWInvestigatorAbility();

	// 返回当前能力对应的调查员，ASC 通过父类的 GetAbilitySystemComponentFromActorInfo 获取。
	UFUNCTION(BlueprintPure, Category="Investigator|Ability")
	AUWInvestigatorCharacter* GetInvestigator() const;

	// 确认调查员存活且持有当前 ASC，再执行 GAS 的标签、消耗和冷却检查。
	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
};
