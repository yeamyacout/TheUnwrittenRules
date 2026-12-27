#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "UWFeedingLampAbility.generated.h"

/** One non-retriggerable GAS activation owns both delays. Re-entry never replaces its deadline. */
UCLASS(Blueprintable)
class THEUNWRITTENRULES_API UUWFeedingLampAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UUWFeedingLampAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.5", Units="s"))
	float WarningSeconds = 1.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.1", Units="s"))
	float BlackoutSeconds = 2.4f;

protected:
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	UFUNCTION()
	void CutPower();
	UFUNCTION()
	void FinishCycle();

	uint32 ActivationSerial = 0;
};
