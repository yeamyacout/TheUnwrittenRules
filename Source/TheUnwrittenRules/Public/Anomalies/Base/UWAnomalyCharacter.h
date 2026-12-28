#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "GameFramework/Character.h"
#include "UWAnomalyCharacter.generated.h"

class UUWAnomalyAttributeSet;
class UUWAnomalyComponent;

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Anomaly", meta=(ShowOnlyInnerProperties))
	FUWAnomalySetup AnomalySetup;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyComponent> AnomalyComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyAttributeSet> Attributes;

protected:
	// 将怪异的类默认配置交给共享组件初始化。
	/** Called after all Blueprint components have begun play, even if a child overrides BeginPlay. */
	UFUNCTION(BlueprintNativeEvent, Category="Anomaly")
	void ConfigureAnomaly();

	// 等蓝图组件就绪后初始化怪异。
	virtual void BeginPlay() override;
	// 清理当前怪异的初始能力、效果和标签。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};
