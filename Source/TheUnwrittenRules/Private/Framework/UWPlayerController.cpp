#include "Framework/UWPlayerController.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"

void AUWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || !ensureMsgf(ExplorationContext, TEXT("Assign the exploration mapping on %s"), *GetClass()->GetName()))
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (Input && !Input->HasMappingContext(ExplorationContext))
	{
		Input->AddMappingContext(ExplorationContext, ExplorationPriority);
		RegisteredInput = Input;
	}
}

void AUWPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RegisteredInput.IsValid() && ExplorationContext)
	{
		RegisteredInput->RemoveMappingContext(ExplorationContext);
		RegisteredInput.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
