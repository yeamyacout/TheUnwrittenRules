#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "UWInvestigatorAbilityGrant.generated.h"

/** 按键能力填写输入标签，常驻或被动能力可留空。 */
USTRUCT(BlueprintType, meta=(DisplayName="调查员能力授予配置"))
struct THEUNWRITTENRULES_API FUWInvestigatorAbilityGrant : public FUWAbilityGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力", meta=(DisplayName="输入标签", Categories="Input"))
	FGameplayTag InputTag;
};
