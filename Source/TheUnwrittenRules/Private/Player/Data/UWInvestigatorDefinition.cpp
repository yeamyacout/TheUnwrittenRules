#include "Player/Data/UWInvestigatorDefinition.h"

#include "Abilities/GameplayAbility.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "GameplayTags/UWGameplayTags.h"

// 在授予前检查初始属性、输入标签及能力和效果列表。
void UUWInvestigatorDefinition::ValidateSetup(FUWGrantValidation& Issues) const
{
	// 报告不符合编辑器范围的数值，保留原始配置。
	auto CheckMinimum = [&Issues](const TCHAR* Field, float Value, float Minimum)
	{
		if (!FMath::IsFinite(Value) || Value < Minimum)
		{
			Issues.Errors.Add(FString::Printf(TEXT("%s must be finite and >= %g."), Field, Minimum));
		}
	};
	CheckMinimum(TEXT("InitialMaxStamina"), InitialMaxStamina, 1.f);
	CheckMinimum(TEXT("WalkSpeed"), WalkSpeed, 1.f);
	CheckMinimum(TEXT("SprintSpeed"), SprintSpeed, 1.f);
	CheckMinimum(TEXT("CrouchSpeed"), CrouchSpeed, 1.f);
	CheckMinimum(TEXT("StaminaConsumptionRate"), StaminaConsumptionRate, 0.f);
	CheckMinimum(TEXT("StaminaRecoveryRate"), StaminaRecoveryRate, 0.f);
	CheckMinimum(TEXT("RecoveryDelay"), RecoveryDelay, 0.f);
	if (!FMath::IsFinite(SprintRestartFraction) || !FMath::IsWithinInclusive(SprintRestartFraction, 0.01f, 1.f))
	{
		Issues.Errors.Add(TEXT("SprintRestartFraction must be between 0.01 and 1."));
	}

	TSet<FGameplayTag> Inputs;
	for (int32 Index = 0; Index < InitialAbilities.Num(); ++Index)
	{
		const auto& Row = InitialAbilities[Index];
		Issues.CheckAbility(Row, Index);
		if (!Row.InputTag.IsValid())
		{
			continue;
		}
		if (!Row.Ability || !Row.InputTag.MatchesTag(UWGameplayTags::Input::Root)
			|| Row.InputTag == UWGameplayTags::Input::Root || Inputs.Contains(Row.InputTag))
		{
			Issues.Errors.Add(FString::Printf(TEXT("InitialAbilities[%d] requires an ability and a unique Input.* tag (%s)."),
				Index, *Row.InputTag.ToString()));
		}
		Inputs.Add(Row.InputTag);
	}
	Issues.CheckEffects(InitialEffects);
}

#if WITH_EDITOR
// 在内容浏览器中报告调查员配置错误。
EDataValidationResult UUWInvestigatorDefinition::IsDataValid(FDataValidationContext& Context) const
{
	FUWGrantValidation Issues;
	ValidateSetup(Issues);
	return Issues.Report(Context, Super::IsDataValid(Context));
}
#endif
