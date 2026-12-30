#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "UWAnomalySetup.generated.h"

class UBehaviorTree;

/** 怪异数据资产中的初始属性、能力、效果和行为树。 */
USTRUCT(BlueprintType, meta=(DisplayName="怪异初始配置"))
struct THEUNWRITTENRULES_API FUWAnomalySetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="怪异标识"))
	FName AnomalyId;

	/** 怪异自身的初始等级，与单个能力的等级相互独立。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="怪异等级", ClampMin="1"))
	int32 AnomalyLevel = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="怪异立场", Categories="Anomaly.Disposition"))
	FGameplayTag Disposition;

	/** 自身等级高于攻击者时，阻止整批击杀后是否反杀攻击者。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异|冲突规则", meta=(DisplayName="允许反杀低等级攻击者"))
	bool bCounterKill = true;

	/** 自身不会因怪异冲突死亡，仍按当前等级判断能否保护同批目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异|冲突规则", meta=(DisplayName="免疫怪异冲突死亡"))
	bool bIndestructible = false;

	/** 怪异生成时授予的能力。移除条目后，下次生成时生效。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="初始能力", TitleProperty="Ability"))
	TArray<FUWAbilityGrant> InitialAbilities;

	/** 自动激活初始能力前，按列表顺序对自身应用效果。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="初始效果", TitleProperty="Effect"))
	TArray<FUWEffectGrant> InitialEffects;

	/** 可留空。控制器会初始化行为树使用的黑板。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="行为树"))
	TObjectPtr<UBehaviorTree> BehaviorTree;
};
