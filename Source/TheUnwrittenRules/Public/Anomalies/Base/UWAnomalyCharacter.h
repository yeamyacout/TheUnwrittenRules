#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "GameFramework/Character.h"
#include "UWAnomalyCharacter.generated.h"

class UUWAnomalyAttributeSet;
class UUWAnomalyComponent;
class UUWAnomalyDefinition;

/** Mobile anomaly with the standard capsule, skeletal mesh and CharacterMovement. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWAnomalyCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	// 配置移动型怪异的转向、AI 和能力组件。
	AUWAnomalyCharacter();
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
