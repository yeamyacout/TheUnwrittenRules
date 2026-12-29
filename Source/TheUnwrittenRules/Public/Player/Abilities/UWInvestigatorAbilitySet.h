#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "UWInvestigatorAbilitySet.generated.h"

/** 可直接在调查员蓝图填写，也可以作为 Data Table 的一行复用。 */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWInvestigatorAbilitySet : public FTableRowBase
{
	GENERATED_BODY()

	/** 同一能力类只授予一次。勾选 Activate On Spawn 后在控制器就绪时尝试激活一次。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GAS", meta=(TitleProperty="Ability"))
	TArray<FUWAbilityGrant> InitialAbilities;

	/** 按列表顺序对自身应用，重复项遵循各 GE 的叠加规则。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GAS", meta=(TitleProperty="Effect"))
	TArray<FUWEffectGrant> InitialEffects;
};
