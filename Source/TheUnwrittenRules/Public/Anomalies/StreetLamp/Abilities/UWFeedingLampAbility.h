#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "UWFeedingLampAbility.generated.h"

class UUWFeedingLamp;

/** The executable graph lives in GA_FeedingLamp. One instance per lamp, one active cycle. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWFeedingLampAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UUWFeedingLampAbility();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.5", Units="s"))
	float WarningSeconds = 1.8f;

	/** Published to the blackboard for the behavior tree's recovery wait. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.1", Units="s"))
	float BlackoutSeconds = 2.4f;

	UFUNCTION(BlueprintPure, Category="Lamp")
	UUWFeedingLamp* GetLamp() const;
};
