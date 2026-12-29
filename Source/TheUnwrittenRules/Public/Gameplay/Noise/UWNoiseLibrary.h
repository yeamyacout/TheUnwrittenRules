#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UWNoiseLibrary.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWNoiseLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 向 AI 听觉报告一次游戏声音，来源负责归属，位置决定追踪点，传播半径以厘米计。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gameplay|Noise")
	static void ReportGameplayNoise(AActor* Source, FVector Location, UPARAM(meta=(Categories="Noise")) FGameplayTag NoiseTag,
		float Loudness, float MaxRange);
};
