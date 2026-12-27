#include "Framework/UWGameMode.h"
#include "Player/UWInvestigatorCharacter.h"

AUWGameMode::AUWGameMode()
{
	DefaultPawnClass = AUWInvestigatorCharacter::StaticClass();
}
