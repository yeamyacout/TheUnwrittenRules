#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "UWGE_StaminaDelta.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWGE_StaminaDelta : public UGameplayEffect
{
	GENERATED_BODY()

public:
	// 通过调用方传入的正负增量结算一次体力变化。
	UUWGE_StaminaDelta();
};
