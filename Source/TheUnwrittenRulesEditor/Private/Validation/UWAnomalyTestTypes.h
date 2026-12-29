#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "UWAnomalyTestTypes.generated.h"

// Editor-only fixtures. Hide them from the gameplay class pickers.
UCLASS(NotBlueprintable, HideDropdown, Transient)
class UUWTestAnomalyAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	// 设置测试能力的实例化方式和执行端。
	UUWTestAnomalyAbility();
	// 记录激活时的怪异等级和手动能力授予状态。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	float LevelAtActivation = 0.f;
	bool bSawManualGrant = false;
	bool bCanAttackBeforeAI = false;
};

UCLASS(NotBlueprintable, HideDropdown, Transient)
class UUWTestManualAnomalyAbility : public UUWTestAnomalyAbility
{
	GENERATED_BODY()
};

UCLASS(NotBlueprintable, HideDropdown, Transient)
class UUWTestAnomalyEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	// 创建持续提高怪异等级的测试效果。
	UUWTestAnomalyEffect();
};
