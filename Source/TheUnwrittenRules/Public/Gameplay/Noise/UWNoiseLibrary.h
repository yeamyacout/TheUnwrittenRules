#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Engine/EngineTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UWNoiseLibrary.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWNoiseLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static constexpr ECollisionChannel DoorChannel = ECC_GameTraceChannel1;

	// 计算声源和接收者之间所有门洞的联合透声比例。
	static float DoorTransmission(const AActor* Source, const FVector& Location, const FVector& Listener);
	// 为本地短音效读取玩家镜头一侧的透声比例。
	static float ListenerTransmission(const AActor* Source, const FVector& Location);

	// 向 AI 听觉报告一次游戏声音，来源负责归属，位置决定追踪点，传播半径以厘米计。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Gameplay|Noise")
	static void ReportGameplayNoise(AActor* Source, FVector Location, UPARAM(meta=(Categories="Noise")) FGameplayTag NoiseTag,
		float Loudness, float MaxRange);
};
