#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "UWAnomalyAIController.generated.h"

class UBehaviorTree;

/** The same controller Blueprint can run different trees for different anomalies. */
UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWAnomalyAIController : public AAIController
{
	GENERATED_BODY()

public:
	// 启动当前怪异指定的行为树。
	UFUNCTION(BlueprintNativeEvent, Category="Anomaly|AI")
	void StartAnomalyBehavior(UBehaviorTree* BehaviorTree);
};
