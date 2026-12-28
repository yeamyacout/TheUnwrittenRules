#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"

void UUWAnomalyAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetAnomalyLevelAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}

void UUWAnomalyAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	if (Attribute == GetAnomalyLevelAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}
