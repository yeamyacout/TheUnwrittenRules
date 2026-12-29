#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

class UAbilitySystemComponent;
class UGameplayAbility;
struct FUWAbilityGrant;
struct FUWEffectGrant;

/** 编辑器和运行时共用同一套授予规则，只报告问题，不改写配置。 */
struct THEUNWRITTENRULES_API FUWGrantValidation
{
	TArray<FString> Errors;
	TArray<FString> Warnings;
	TSet<UClass*> SeenAbilities;

	// 校验一行能力并识别重复的能力类。
	void CheckAbility(const FUWAbilityGrant& Row, int32 Index);
	// 按顺序检查效果，保留同类效果的叠加配置。
	void CheckEffects(const TArray<FUWEffectGrant>& Effects);
	// 检查能力和效果的类、等级及重复配置。
	void CheckRows(const TArray<FUWAbilityGrant>& Abilities, const TArray<FUWEffectGrant>& Effects);
	// 输出实际配置来源和问题，返回是否可以继续授予。
	bool Report(const FString& Source) const;
#if WITH_EDITOR
	// 将错误和警告显示在编辑器的资产验证结果中。
	EDataValidationResult Report(FDataValidationContext& Context, EDataValidationResult Parent) const;
#endif
};

/** 只记录一个来源授予的能力与持续效果，供该来源结束时回收。 */
struct THEUNWRITTENRULES_API FUWGrantedHandles
{
	// 授予已通过配置校验的能力，仅对新增能力返回有效句柄。
	bool GiveAbility(UAbilitySystemComponent& ASC, UObject* Source, FGameplayAbilitySpecHandle& OutHandle,
		TSubclassOf<UGameplayAbility> Ability, int32 Level, FGameplayTag InputTag = FGameplayTag());

	// 应用已通过配置校验的效果，仅记录需要回收的持续效果。
	bool ApplyEffect(UAbilitySystemComponent& ASC, UObject* Source, const FUWEffectGrant& Row);

	// 只取消仍在执行的能力，避免重复通知已结束的实例。
	static void CancelIfActive(UAbilitySystemComponent& ASC, FGameplayAbilitySpecHandle Handle);

	// 取消活动能力并回收当前来源授予的能力和效果。
	void RemoveFrom(UAbilitySystemComponent& ASC);

private:
	TArray<FGameplayAbilitySpecHandle> Abilities;
	TArray<FActiveGameplayEffectHandle> Effects;
};
