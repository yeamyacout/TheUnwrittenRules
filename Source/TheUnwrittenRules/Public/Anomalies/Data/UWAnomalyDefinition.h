#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "Engine/DataAsset.h"
#include "UWAnomalyDefinition.generated.h"

struct FUWGrantValidation;

/** 固定型和移动型怪异共用的初始配置，运行时状态由各实例的能力组件管理。 */
UCLASS(BlueprintType, meta=(DisplayName="怪异配置"))
class THEUNWRITTENRULES_API UUWAnomalyDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// 检查等级、初始授予和可选的行为树。
	virtual void ValidateSetup(FUWGrantValidation& Issues) const;
#if WITH_EDITOR
	// 在编辑器验证数据资产时报告错误。
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪异", meta=(DisplayName="怪异初始配置", ShowOnlyInnerProperties))
	FUWAnomalySetup AnomalySetup;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="移动怪异|交互", meta=(DisplayName="推门力量", ClampMin="0"))
	float DoorPushStrength = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="移动怪异|性能", meta=(DisplayName="全速更新距离", ClampMin="0", Units="cm"))
	float FullRateDistance = 2000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="移动怪异|性能", meta=(DisplayName="中距离更新上限", ClampMin="0", Units="cm"))
	float MediumRateDistance = 5000.f;
};
