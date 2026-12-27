#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UWGameMode.generated.h"

// BP_UWGameMode selects the pawn and controller used by the town.
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWGameMode : public AGameModeBase
{
	GENERATED_BODY()
};
