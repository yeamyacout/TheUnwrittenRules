#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UWAnomalySignificance.generated.h"

UCLASS()
class UUWAnomalySignificance : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 为整个游戏世界共用一次低频视点采样。
	virtual void OnWorldBeginPlay(UWorld& World) override;
	// 世界卸载时停止评分。
	virtual void Deinitialize() override;

private:
	// 在游戏线程采样后交给引擎批量评估。
	void UpdateView();
	FTimerHandle ViewTimer;
};
