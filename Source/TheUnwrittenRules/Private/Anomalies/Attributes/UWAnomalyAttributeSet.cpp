#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"

// 限制怪异当前等级，确保最低为一级。
void UUWAnomalyAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetAnomalyLevelAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}

// 限制怪异基础等级，确保最低为一级。
void UUWAnomalyAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	if (Attribute == GetAnomalyLevelAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}
