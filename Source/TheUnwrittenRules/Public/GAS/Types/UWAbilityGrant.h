#pragma once

#include "CoreMinimal.h"
#include "UWAbilityGrant.generated.h"

class UGameplayAbility;

USTRUCT(BlueprintType, meta=(DisplayName="能力授予配置"))
struct THEUNWRITTENRULES_API FUWAbilityGrant
{
	GENERATED_BODY()

	/** 选择要授予的能力类。相同能力类只授予一次。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力", meta=(DisplayName="能力类"))
	TSubclassOf<UGameplayAbility> Ability;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力", meta=(DisplayName="能力等级", ClampMin="1"))
	int32 Level = 1;

	/** 所有能力和初始效果授予完毕后尝试激活一次。由行为树触发的能力应关闭此选项。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力", meta=(DisplayName="生成时自动激活"))
	bool bActivateOnSpawn = false;
};
