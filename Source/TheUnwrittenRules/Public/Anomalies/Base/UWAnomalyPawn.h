#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "GameFramework/Pawn.h"
#include "UWAnomalyPawn.generated.h"

class UUWAnomalyAttributeSet;
class UUWAnomalyComponent;
class UUWAnomalyDefinition;

/** Fixed anomaly with a scene root for the Blueprint's own geometry and sensors. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWAnomalyPawn : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	// 创建固定型怪异的场景根节点并配置 AI 和能力组件。
	AUWAnomalyPawn();
	// 返回当前怪异的能力系统组件。
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** 选择共享配置。关卡中的实例也可以单独指定其他配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(ExposeOnSpawn=true))
	TObjectPtr<UUWAnomalyDefinition> AnomalyDefinition;

	// 读取数据资产中的配置，兼容仍使用内联配置的旧蓝图。
	UFUNCTION(BlueprintGetter, Category="Anomaly")
	FUWAnomalySetup GetAnomalySetup() const;

	// 保留原序列化字段和蓝图取值节点，迁移后不再提供第二套可编辑配置。
	UPROPERTY(BlueprintReadOnly, BlueprintGetter=GetAnomalySetup, Category="Anomaly")
	FUWAnomalySetup AnomalySetup;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyComponent> AnomalyComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyAttributeSet> Attributes;

protected:
	// 将怪异的有效配置交给共享组件初始化。
	/** Called after all Blueprint components have begun play, even if a child overrides BeginPlay. */
	UFUNCTION(BlueprintNativeEvent, Category="Anomaly")
	void ConfigureAnomaly();

	// 等蓝图组件就绪后初始化怪异。
	virtual void BeginPlay() override;
	// 清理当前怪异的初始能力、效果和标签。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};
