#include "GAS/Types/UWGrantedHandles.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "GAS/Types/UWEffectGrant.h"
#include "GameplayEffect.h"
#include "GAS/Types/UWAbilityGrant.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

// 检查能力和效果的类、等级及重复配置。
void FUWGrantValidation::CheckRows(const TArray<FUWAbilityGrant>& Abilities, const TArray<FUWEffectGrant>& Effects)
{
	for (int32 Index = 0; Index < Abilities.Num(); ++Index)
	{
		CheckAbility(Abilities[Index], Index);
	}
	CheckEffects(Effects);
}

// 校验一行能力并识别重复的能力类。
void FUWGrantValidation::CheckAbility(const FUWAbilityGrant& Row, int32 Index)
{
	if (!Row.Ability)
	{
		Warnings.Add(FString::Printf(TEXT("InitialAbilities[%d] is empty and will be skipped."), Index));
	}
	else if (Row.Level < 1 || Row.Ability->HasAnyClassFlags(CLASS_Abstract))
	{
		Errors.Add(FString::Printf(TEXT("InitialAbilities[%d] needs a concrete ability and Level >= 1."), Index));
	}
	else if (SeenAbilities.Contains(Row.Ability.Get()))
	{
		Warnings.Add(FString::Printf(TEXT("InitialAbilities[%d] duplicates %s. First grant wins."), Index, *Row.Ability->GetName()));
	}
	else
	{
		SeenAbilities.Add(Row.Ability.Get());
	}
}

// 按顺序检查效果，保留同类效果的叠加配置。
void FUWGrantValidation::CheckEffects(const TArray<FUWEffectGrant>& Effects)
{
	for (int32 Index = 0; Index < Effects.Num(); ++Index)
	{
		const auto& Row = Effects[Index];
		if (!Row.Effect)
		{
			Warnings.Add(FString::Printf(TEXT("InitialEffects[%d] is empty and will be skipped."), Index));
		}
		else if (!FMath::IsFinite(Row.Level) || Row.Level < 1.f || Row.Effect->HasAnyClassFlags(CLASS_Abstract))
		{
			Errors.Add(FString::Printf(TEXT("InitialEffects[%d] needs a concrete effect and finite Level >= 1."), Index));
		}
	}
}

// 输出实际配置来源和问题，返回是否可以继续授予。
bool FUWGrantValidation::Report(const FString& Source) const
{
	for (const FString& Warning : Warnings)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: %s"), *Source, *Warning);
	}
	for (const FString& Error : Errors)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: %s"), *Source, *Error);
	}
	return Errors.IsEmpty();
}

#if WITH_EDITOR
// 将错误和警告显示在编辑器的资产验证结果中。
EDataValidationResult FUWGrantValidation::Report(FDataValidationContext& Context, EDataValidationResult Parent) const
{
	for (const FString& Warning : Warnings)
	{
		Context.AddWarning(FText::FromString(Warning));
	}
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	return Errors.IsEmpty() && Parent != EDataValidationResult::Invalid
		? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif

// 只为新增能力填写句柄，区分跳过空行或重复项与授予失败。
bool FUWGrantedHandles::GiveAbility(UAbilitySystemComponent& ASC, UObject* Source, FGameplayAbilitySpecHandle& OutHandle,
	TSubclassOf<UGameplayAbility> Ability, int32 Level, FGameplayTag InputTag)
{
	OutHandle = FGameplayAbilitySpecHandle();
	if (!Ability || ASC.FindAbilitySpecFromClass(Ability))
	{
		return true;
	}
	FGameplayAbilitySpec Spec(Ability, Level, INDEX_NONE, Source);
	if (InputTag.IsValid())
	{
		Spec.GetDynamicSpecSourceTags().AddTag(InputTag);
	}
	OutHandle = ASC.GiveAbility(Spec);
	if (!OutHandle.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("%s: failed to grant %s."), *GetPathNameSafe(Source), *Ability->GetName());
		return false;
	}
	Abilities.Add(OutHandle);
	return true;
}

// 保留效果来源和等级，让每个效果自行决定叠加规则。
bool FUWGrantedHandles::ApplyEffect(UAbilitySystemComponent& ASC, UObject* Source, const FUWEffectGrant& Row)
{
	if (!Row.Effect)
	{
		return false;
	}
	FGameplayEffectContextHandle Context = ASC.MakeEffectContext();
	Context.AddSourceObject(Source);
	const auto Spec = ASC.MakeOutgoingSpec(Row.Effect, Row.Level, Context);
	if (!Spec.IsValid())
	{
		return false;
	}
	const auto Handle = ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	if (Handle.IsValid())
	{
		Effects.Add(Handle);
	}
	// 即时效果成功时没有持续句柄。
	return Handle.WasSuccessfullyApplied();
}

// 仅对当前仍在运行的能力发送取消事件。
void FUWGrantedHandles::CancelIfActive(UAbilitySystemComponent& ASC, FGameplayAbilitySpecHandle Handle)
{
	const auto* Spec = Handle.IsValid() ? ASC.FindAbilitySpecFromHandle(Handle) : nullptr;
	if (Spec && Spec->IsActive())
	{
		ASC.CancelAbilityHandle(Handle);
	}
}

// 先移出句柄再触发取消回调，避免重复清理或误删其他来源的授予。
void FUWGrantedHandles::RemoveFrom(UAbilitySystemComponent& ASC)
{
	const auto GrantedAbilities = MoveTemp(Abilities);
	const auto GrantedEffects = MoveTemp(Effects);
	for (const FGameplayAbilitySpecHandle Handle : GrantedAbilities)
	{
		CancelIfActive(ASC, Handle);
		ASC.ClearAbility(Handle);
	}
	for (const FActiveGameplayEffectHandle Handle : GrantedEffects)
	{
		ASC.RemoveActiveGameplayEffect(Handle, 1);
	}
}
