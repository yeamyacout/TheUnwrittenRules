#include "Player/Effects/UWGE_StaminaDelta.h"

#include "GameplayTags/UWGameplayTags.h"
#include "Player/Attributes/UWInvestigatorAttributeSet.h"

// 使用同一即时效果处理冲刺扣减和延迟恢复。
UUWGE_StaminaDelta::UUWGE_StaminaDelta()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FSetByCallerFloat Delta;
	Delta.DataTag = UWGameplayTags::Data::Investigator::StaminaDelta;
	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UUWInvestigatorAttributeSet::GetStaminaAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Delta);
}
