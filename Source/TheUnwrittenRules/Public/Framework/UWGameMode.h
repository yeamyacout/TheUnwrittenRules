#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UWGameMode.generated.h"

class AUWAnomalyPawn;
class AUWInvestigatorCharacter;

// BP_UWGameMode selects the pawn, controller and encounter classes used by the town.
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	virtual void StartPlay() override;

	// A lethal rule is final. Retain the controller and its local input mapping across the handoff.
	bool ConsumeInvestigator(AUWInvestigatorCharacter* Investigator);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Town|Encounters")
	TSubclassOf<AUWAnomalyPawn> FeedingLampClass;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Town|Encounters")
	FName FeedingLampMarker = TEXT("UW.Lamp");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Town|Investigator", meta=(ClampMin="0.3", Units="s"))
	float RestartDelay = 1.1f;

private:
	void RestartInvestigator(TWeakObjectPtr<APlayerController> Player,
		TWeakObjectPtr<AUWInvestigatorCharacter> Previous, int32 AttemptsLeft);
};
