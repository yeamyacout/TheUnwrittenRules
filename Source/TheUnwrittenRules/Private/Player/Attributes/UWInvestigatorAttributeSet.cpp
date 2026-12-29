#include "Player/Attributes/UWInvestigatorAttributeSet.h"

// 体力上限至少为一点，其他速率和速度允许降到零。
void UUWInvestigatorAttributeSet::ClampAttribute(const FGameplayAttribute& Attribute, float& Value) const
{
	if (Attribute == GetStaminaAttribute())
	{
		Value = FMath::Clamp(Value, 0.f, GetMaxStamina());
	}
	else
	{
		Value = FMath::Max(Attribute == GetMaxStaminaAttribute() ? 1.f : 0.f, Value);
	}
}

// 限制效果计算后的体力、速率和速度。
void UUWInvestigatorAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

// 限制基础值，防止耗尽后出现负体力或恢复溢出。
void UUWInvestigatorAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

// 上限降低时同步收紧已保存的体力。
void UUWInvestigatorAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxStaminaAttribute() && Stamina.GetBaseValue() > NewValue)
	{
		GetOwningAbilitySystemComponentChecked()->SetNumericAttributeBase(GetStaminaAttribute(), NewValue);
	}
}
