#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "UWAnomalyAttributeSet.generated.h"

/** Shared power level, available to Gameplay Effect modifiers on both pawn families. */
UCLASS()
class THEUNWRITTENRULES_API UUWAnomalyAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category="Anomaly")
	FGameplayAttributeData AnomalyLevel = FGameplayAttributeData(1.f);

	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWAnomalyAttributeSet, AnomalyLevel)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(AnomalyLevel)

	// 限制怪异当前等级，确保最低为一级。
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	// 限制怪异基础等级，确保最低为一级。
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
};
