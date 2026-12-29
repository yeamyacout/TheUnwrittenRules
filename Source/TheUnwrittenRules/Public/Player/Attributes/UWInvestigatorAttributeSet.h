#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "UWInvestigatorAttributeSet.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWInvestigatorAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category="Investigator|Stamina")
	FGameplayAttributeData Stamina = FGameplayAttributeData(100.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, Stamina)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(Stamina)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Stamina")
	FGameplayAttributeData MaxStamina = FGameplayAttributeData(100.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, MaxStamina)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxStamina)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Stamina")
	FGameplayAttributeData StaminaConsumptionRate = FGameplayAttributeData(0.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, StaminaConsumptionRate)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(StaminaConsumptionRate)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Stamina")
	FGameplayAttributeData StaminaRecoveryRate = FGameplayAttributeData(0.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, StaminaRecoveryRate)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(StaminaRecoveryRate)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Movement")
	FGameplayAttributeData WalkSpeed = FGameplayAttributeData(0.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, WalkSpeed)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(WalkSpeed)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Movement")
	FGameplayAttributeData SprintSpeed = FGameplayAttributeData(0.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, SprintSpeed)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(SprintSpeed)

	UPROPERTY(BlueprintReadOnly, Category="Investigator|Movement")
	FGameplayAttributeData CrouchSpeed = FGameplayAttributeData(0.f);
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UUWInvestigatorAttributeSet, CrouchSpeed)
	GAMEPLAYATTRIBUTE_VALUE_GETTER(CrouchSpeed)

	// 限制效果计算后的体力、速率和速度。
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	// 限制基础值，防止耗尽后出现负体力或恢复溢出。
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	// 上限降低时同步收紧已保存的体力。
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;

private:
	// 为基础值和当前值使用相同的合法范围。
	void ClampAttribute(const FGameplayAttribute& Attribute, float& Value) const;
};
