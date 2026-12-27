#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UWPlayerController.generated.h"

class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;

/** Owns local input mappings across changes of investigator. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TObjectPtr<UInputMappingContext> ExplorationContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	int32 ExplorationPriority = 0;

private:
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredInput;
};
