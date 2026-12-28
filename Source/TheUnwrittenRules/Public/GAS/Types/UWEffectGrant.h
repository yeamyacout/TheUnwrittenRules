#pragma once

#include "CoreMinimal.h"
#include "UWEffectGrant.generated.h"

class UGameplayEffect;

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWEffectGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> Effect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="1"))
	float Level = 1.f;
};
