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
	UUWTestAnomalyAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	float LevelAtActivation = 0.f;
	bool bSawManualGrant = false;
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
	UUWTestAnomalyEffect();
};
