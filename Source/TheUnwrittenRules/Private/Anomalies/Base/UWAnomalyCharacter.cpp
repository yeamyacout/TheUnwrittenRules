#include "Anomalies/Base/UWAnomalyCharacter.h"

#include "AbilitySystemComponent.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "GameFramework/CharacterMovementComponent.h"

AUWAnomalyCharacter::AUWAnomalyCharacter()
{
	GetCharacterMovement()->bOrientRotationToMovement = true;
	bUseControllerRotationYaw = false;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AUWAnomalyAIController::StaticClass();
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<UUWAnomalyAttributeSet>(TEXT("AnomalyAttributes"));
	AnomalyComponent = CreateDefaultSubobject<UUWAnomalyComponent>(TEXT("AnomalyComponent"));
}

UAbilitySystemComponent* AUWAnomalyCharacter::GetAbilitySystemComponent() const
{
	return Abilities;
}

void AUWAnomalyCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(this) && !IsActorBeingDestroyed())
	{
		ConfigureAnomaly();
	}
}

void AUWAnomalyCharacter::ConfigureAnomaly_Implementation()
{
	AnomalyComponent->InitializeAnomaly(AnomalySetup);
}

void AUWAnomalyCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	AnomalyComponent->ShutdownAnomaly();
	Super::EndPlay(Reason);
}
