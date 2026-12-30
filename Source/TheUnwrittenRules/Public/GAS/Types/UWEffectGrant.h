#pragma once

#include "CoreMinimal.h"
#include "UWEffectGrant.generated.h"

class UGameplayEffect;

USTRUCT(BlueprintType, meta=(DisplayName="效果授予配置"))
struct THEUNWRITTENRULES_API FUWEffectGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="效果", meta=(DisplayName="效果类"))
	TSubclassOf<UGameplayEffect> Effect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="效果", meta=(DisplayName="效果等级", ClampMin="1"))
	float Level = 1.f;
};
