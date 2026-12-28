#pragma once

#include "CoreMinimal.h"
#include "UWAbilityGrant.generated.h"

class UGameplayAbility;

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAbilityGrant
{
	GENERATED_BODY()

	/** Any Gameplay Ability class. A repeated class is granted only once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability")
	TSubclassOf<UGameplayAbility> Ability;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability", meta=(ClampMin="1"))
	int32 Level = 1;

	/** Try once after all grants and initial effects. Leave off for tree-driven actions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability")
	bool bActivateOnSpawn = false;
};
