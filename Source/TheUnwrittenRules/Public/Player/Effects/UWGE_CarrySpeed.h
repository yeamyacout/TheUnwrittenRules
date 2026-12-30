#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "UWGE_CarrySpeed.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWGE_CarrySpeed : public UGameplayEffect
{
	GENERATED_BODY()

public:
	// 用持有物品的倍率修正移动属性，在放下物品时移除。
	UUWGE_CarrySpeed();
};
