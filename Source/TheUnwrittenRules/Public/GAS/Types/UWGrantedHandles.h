#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayAbilitySpecHandle.h"

class UAbilitySystemComponent;
class UGameplayAbility;
struct FUWEffectGrant;

/** 只记录一个来源授予的能力与持续效果，供该来源结束时回收。 */
struct THEUNWRITTENRULES_API FUWGrantedHandles
{
	// 跳过空类、抽象类和已授予的能力，返回本次新增的句柄。
	FGameplayAbilitySpecHandle GiveAbility(UAbilitySystemComponent& ASC, UObject* Source,
		TSubclassOf<UGameplayAbility> Ability, int32 Level = 1);

	// 按配置对自身应用效果，仅记录需要回收的持续效果。
	void ApplyEffect(UAbilitySystemComponent& ASC, UObject* Source, const FUWEffectGrant& Row);

	// 只取消仍在执行的能力，避免重复通知已结束的实例。
	static void CancelIfActive(UAbilitySystemComponent& ASC, FGameplayAbilitySpecHandle Handle);

	// 取消活动能力并回收当前来源授予的能力和效果。
	void RemoveFrom(UAbilitySystemComponent& ASC);

private:
	TArray<FGameplayAbilitySpecHandle> Abilities;
	TArray<FActiveGameplayEffectHandle> Effects;
};
