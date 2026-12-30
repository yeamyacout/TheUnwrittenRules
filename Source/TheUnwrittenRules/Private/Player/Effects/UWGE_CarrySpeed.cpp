#include "Player/Effects/UWGE_CarrySpeed.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/Attributes/UWInvestigatorAttributeSet.h"

// 通过 GAS 叠加持物移速，保留原有基础值和其他效果。
UUWGE_CarrySpeed::UUWGE_CarrySpeed()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FSetByCallerFloat Scale;
	Scale.DataTag = UWGameplayTags::Data::Investigator::CarrySpeed;
	using Attr = UUWInvestigatorAttributeSet;
	for (const auto& Attribute : { Attr::GetWalkSpeedAttribute(), Attr::GetCrouchSpeedAttribute(), Attr::GetSprintSpeedAttribute() })
	{
		auto& Modifier = Modifiers.AddDefaulted_GetRef();
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Scale);
	}
}
