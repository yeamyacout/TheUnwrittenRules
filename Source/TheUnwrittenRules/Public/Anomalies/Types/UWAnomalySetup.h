#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "UWAnomalySetup.generated.h"

class UBehaviorTree;

/** 怪异数据资产中的初始属性、能力、效果和行为树。 */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAnomalySetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly")
	FName AnomalyId;

	/** Starting value of the GAS Anomaly Level attribute, independent of ability levels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(ClampMin="1"))
	int32 AnomalyLevel = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(Categories="Anomaly.Disposition"))
	FGameplayTag Disposition;

	/** Grant at spawn. Removing a row removes that grant on the next spawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(TitleProperty="Ability"))
	TArray<FUWAbilityGrant> InitialAbilities;

	/** Apply to self, in order, before activating any startup abilities. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(TitleProperty="Effect"))
	TArray<FUWEffectGrant> InitialEffects;

	/** Optional. The AI controller initializes the tree's own blackboard. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly")
	TObjectPtr<UBehaviorTree> BehaviorTree;
};
