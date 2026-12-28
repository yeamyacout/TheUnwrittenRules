#include "Anomalies/Base/UWAnomalyPawn.h"

#include "AbilitySystemComponent.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "Components/SceneComponent.h"

AUWAnomalyPawn::AUWAnomalyPawn()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetCanAffectNavigationGeneration(false);
	bUseControllerRotationYaw = false;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AUWAnomalyAIController::StaticClass();
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<UUWAnomalyAttributeSet>(TEXT("AnomalyAttributes"));
	AnomalyComponent = CreateDefaultSubobject<UUWAnomalyComponent>(TEXT("AnomalyComponent"));
}

UAbilitySystemComponent* AUWAnomalyPawn::GetAbilitySystemComponent() const
{
	return Abilities;
}

void AUWAnomalyPawn::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(this) && !IsActorBeingDestroyed())
	{
		ConfigureAnomaly();
	}
}

void AUWAnomalyPawn::ConfigureAnomaly_Implementation()
{
	AnomalyComponent->InitializeAnomaly(AnomalySetup);
}

void AUWAnomalyPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	AnomalyComponent->ShutdownAnomaly();
	Super::EndPlay(Reason);
}
