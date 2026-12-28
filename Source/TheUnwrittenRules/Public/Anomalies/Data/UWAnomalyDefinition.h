#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "Engine/DataAsset.h"
#include "UWAnomalyDefinition.generated.h"

/** 固定型和移动型怪异共用的初始配置，运行时状态由各实例的能力组件管理。 */
UCLASS(BlueprintType, meta=(DisplayName="Anomaly Definition"))
class THEUNWRITTENRULES_API UUWAnomalyDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(ShowOnlyInnerProperties))
	FUWAnomalySetup AnomalySetup;
};
