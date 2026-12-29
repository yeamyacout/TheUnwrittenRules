#include "GAS/Types/UWGrantedHandles.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "GAS/Types/UWEffectGrant.h"
#include "GameplayEffect.h"

// 同类能力只授予一次，避免重复绑定和重复激活。
FGameplayAbilitySpecHandle FUWGrantedHandles::GiveAbility(UAbilitySystemComponent& ASC,
	UObject* Source, TSubclassOf<UGameplayAbility> Ability, int32 Level)
{
	if (!Ability || Ability->HasAnyClassFlags(CLASS_Abstract) || ASC.FindAbilitySpecFromClass(Ability))
	{
		return {};
	}
	const auto Handle = ASC.GiveAbility(FGameplayAbilitySpec(Ability, FMath::Max(1, Level), INDEX_NONE, Source));
	if (Handle.IsValid())
	{
		Abilities.Add(Handle);
	}
	return Handle;
}

// 保留效果来源和等级，让每个效果自行决定叠加规则。
void FUWGrantedHandles::ApplyEffect(UAbilitySystemComponent& ASC, UObject* Source, const FUWEffectGrant& Row)
{
	if (!Row.Effect || Row.Effect->HasAnyClassFlags(CLASS_Abstract))
	{
		return;
	}
	FGameplayEffectContextHandle Context = ASC.MakeEffectContext();
	Context.AddSourceObject(Source);
	const auto Spec = ASC.MakeOutgoingSpec(Row.Effect, FMath::Max(1.f, Row.Level), Context);
	if (Spec.IsValid())
	{
		const auto Handle = ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		if (Handle.IsValid())
		{
			Effects.Add(Handle);
		}
	}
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
