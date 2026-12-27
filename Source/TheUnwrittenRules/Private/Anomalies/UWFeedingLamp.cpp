#include "Anomalies/UWFeedingLamp.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Anomalies/UWFeedingLampAbility.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace UW::Lamp
{
	constexpr float Height = 345.f;
	constexpr float PavingTolerance = 15.f;
}

AUWFeedingLamp::AUWFeedingLamp()
{
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	SetCanAffectNavigationGeneration(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PoolCentre")));
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	Fixture = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fixture"));
	Fixture->SetupAttachment(RootComponent);
	Fixture->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Fixture->SetGenerateOverlapEvents(false);
	Fixture->SetCanEverAffectNavigation(false);

	// Only the column blocks movement. A convex hull around the arm would close the whole street.
	Post = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CastIronPost"));
	Post->SetupAttachment(RootComponent);
	Post->InitCapsuleSize(19.f, 225.f);
	Post->SetRelativeLocation(FVector(0, 345, 225));
	Post->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Post->SetGenerateOverlapEvents(false);
	Post->CanCharacterStepUpOn = ECB_No;

	Proximity = CreateDefaultSubobject<UBoxComponent>(TEXT("Proximity"));
	Proximity->SetupAttachment(RootComponent);
	Proximity->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Proximity->SetCollisionResponseToAllChannels(ECR_Ignore);
	Proximity->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Proximity->SetGenerateOverlapEvents(true);
	Proximity->SetCanEverAffectNavigation(false);

	Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("LightPool"));
	Beam->SetupAttachment(RootComponent);
	Beam->SetRelativeLocation(FVector(0, 0, UW::Lamp::Height));
	Beam->SetRelativeRotation(FRotator(-90, 0, 0));
	Beam->SetIntensityUnits(ELightUnits::Candelas);
	Beam->SetAttenuationRadius(760.f);
	Beam->SetCastShadows(false);
	Halo = CreateDefaultSubobject<UPointLightComponent>(TEXT("LanternGlow"));
	Halo->SetupAttachment(RootComponent);
	Halo->SetRelativeLocation(Beam->GetRelativeLocation());
	Halo->SetIntensityUnits(ELightUnits::Candelas);
	Halo->SetAttenuationRadius(920.f);
	Halo->SetCastShadows(false);

	Filament = CreateDefaultSubobject<UAudioComponent>(TEXT("Filament"));
	Filament->SetupAttachment(RootComponent);
	Filament->SetRelativeLocation(Beam->GetRelativeLocation());
	Filament->SetAutoActivate(false);
	Filament->SetOverrideAttenuation(true);
	FSoundAttenuationSettings Attenuation;
	Attenuation.AttenuationShapeExtents = FVector(250.f, 0.f, 0.f);
	Attenuation.FalloffDistance = 950.f;
	Filament->SetAttenuationOverrides(Attenuation);
	Filament->SetVolumeMultiplier(.44f);
}

UAbilitySystemComponent* AUWFeedingLamp::GetAbilitySystemComponent() const
{
	return Abilities;
}

void AUWFeedingLamp::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ConfigureFixture();
}

void AUWFeedingLamp::ConfigureFixture()
{
	Fixture->SetStaticMesh(FixtureMesh);
	const float HalfHeight = (UW::Lamp::Height + UW::Lamp::PavingTolerance) * .5f;
	Proximity->SetRelativeLocation(FVector(0, 0, UW::Lamp::Height - HalfHeight));
	Proximity->SetBoxExtent(FVector(Radius, Radius, HalfHeight));
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Radius, UW::Lamp::Height));
	Beam->SetOuterConeAngle(Angle + 1.f);
	Beam->SetInnerConeAngle(Angle - 1.f);
	SetOutput(LitTint, 1.f);
}

void AUWFeedingLamp::BeginPlay()
{
	Super::BeginPlay();
	bEndingPlay = false;
	LastBoard.Reset();
	LastInvestigator.Reset();
	Phase = EUWLampPhase::Lit;
	CycleNumber = 0;
	ConfigureFixture();
	Abilities->InitAbilityActorInfo(this, this);
	if (HasAuthority() && ensureMsgf(FeedingAbility, TEXT("Assign the lamp ability in %s"), *GetName()))
	{
		CycleHandle = Abilities->GiveAbility(FGameplayAbilitySpec(FeedingAbility, 1));
		OnActorBeginOverlap.AddUniqueDynamic(this, &ThisClass::WakeForPawn);
		SetActorTickEnabled(true); // Also handle a player already standing under the lamp.
	}
}

void AUWFeedingLamp::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	LastBoard.Reset();
	SetActorTickEnabled(true); // OnPossess initializes the new blackboard after this call.
}

void AUWFeedingLamp::UnPossessed()
{
	if (CycleHandle.IsValid() && !bEndingPlay)
	{
		Abilities->CancelAbilityHandle(CycleHandle);
	}
	SetActorTickEnabled(false);
	LastBoard.Reset();
	Super::UnPossessed();
}

void AUWFeedingLamp::EndPlay(const EEndPlayReason::Type Reason)
{
	bEndingPlay = true;
	OnActorBeginOverlap.RemoveDynamic(this, &ThisClass::WakeForPawn);
	SetActorTickEnabled(false);
	Filament->Stop();
	if (CycleHandle.IsValid())
	{
		const FGameplayAbilitySpec* Spec = Abilities->FindAbilitySpecFromHandle(CycleHandle);
		if (Spec && Spec->IsActive())
		{
			Abilities->CancelAbilityHandle(CycleHandle);
		}
		Abilities->ClearAbility(CycleHandle);
		CycleHandle = {};
	}
	Super::EndPlay(Reason);
}

void AUWFeedingLamp::WakeForPawn(AActor* Overlapped, AActor* Other)
{
	if (!bEndingPlay && GetController() && Other && Other->IsA<AUWInvestigatorCharacter>())
	{
		SetActorTickEnabled(true);
	}
}

bool AUWFeedingLamp::IsInLightPool(FVector Location) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	return Local.Z >= -UW::Lamp::PavingTolerance && Local.Z < UW::Lamp::Height
		&& Local.SizeSquared2D() <= FMath::Square(Radius);
}

bool AUWFeedingLamp::CollectOccupants(TArray<AUWInvestigatorCharacter*>& Out) const
{
	TArray<AActor*> Nearby;
	Proximity->GetOverlappingActors(Nearby, AUWInvestigatorCharacter::StaticClass());
	for (AActor* Actor : Nearby)
	{
		auto* Investigator = Cast<AUWInvestigatorCharacter>(Actor);
		if (IsValid(Investigator) && Investigator->IsPlayerControlled()
			&& Investigator->GetActorEnableCollision() && IsInLightPool(Investigator->GetActorLocation()))
		{
			Out.Add(Investigator);
		}
	}
	return !Nearby.IsEmpty();
}

bool AUWFeedingLamp::HasInvestigatorInLight() const
{
	return !SnapshotLightPool().IsEmpty();
}

TArray<AUWInvestigatorCharacter*> AUWFeedingLamp::SnapshotLightPool() const
{
	TArray<AUWInvestigatorCharacter*> Occupants;
	CollectOccupants(Occupants);
	return Occupants;
}

void AUWFeedingLamp::PublishReading(AUWInvestigatorCharacter* Investigator)
{
	auto* AI = Cast<AAIController>(GetController());
	UBlackboardComponent* Board = AI ? AI->GetBlackboardComponent() : nullptr;
	if (!Board || bEndingPlay || !CycleHandle.IsValid())
	{
		return;
	}
	if (LastBoard.Get() == Board && LastPhase == Phase && !LastInvestigator.IsStale()
		&& LastInvestigator.Get() == Investigator)
	{
		return;
	}
	LastBoard = Board;
	LastPhase = Phase;
	LastInvestigator = Investigator;
	UpdateLampBlackboard(Board, Investigator, Phase, FMath::Max(.1f, FeedingAbility.GetDefaultObject()->BlackoutSeconds));
}

void AUWFeedingLamp::RefreshReading()
{
	// The box only wakes the precise circle test. No decision or ability activation happens here.
	TArray<AUWInvestigatorCharacter*> Occupants;
	const bool bNearby = CollectOccupants(Occupants);
	SetActorTickEnabled(bNearby || Phase == EUWLampPhase::Warning);
	PublishReading(Occupants.IsEmpty() ? nullptr : Occupants[0]);
}

void AUWFeedingLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || bEndingPlay || !CycleHandle.IsValid())
	{
		return;
	}
	RefreshReading();
	if (Phase == EUWLampPhase::Warning)
	{
		const float T = FMath::Clamp(float(GetWorld()->GetTimeSeconds() - WarningStart) / WarningDuration, 0.f, 1.f);
		const float Pulse = FMath::Square(FMath::Cos(2.f * PI * T));
		SetOutput(FMath::Lerp(LitTint, WarningTint, .5f + .5f * T), .13f + 1.25f * Pulse);
	}
}

void AUWFeedingLamp::SetOutput(const FLinearColor& Tint, float Strength)
{
	Beam->SetLightColor(Tint);
	Halo->SetLightColor(Tint);
	Beam->SetIntensity(BeamCandelas * Strength);
	Halo->SetIntensity(Phase == EUWLampPhase::Warning
		? WarningSpillCandelas * (.42f + .58f * Strength) : 70.f * Strength);
	const FLinearColor Glow = Tint * (12.f * Strength);
	Fixture->SetCustomPrimitiveDataVector4(0, FVector4(Glow.R, Glow.G, Glow.B, 1.f));
}

void AUWFeedingLamp::PlayCue(USoundBase* Sound, float Duration)
{
	Filament->Stop();
	if (Sound)
	{
		Filament->SetSound(Sound);
		Filament->SetPitchMultiplier(Duration > 0.f ? FMath::Clamp(Sound->GetDuration() / Duration, .5f, 2.f) : 1.f);
		Filament->Play();
	}
}

int32 AUWFeedingLamp::StartWarning(float Seconds)
{
	if (bEndingPlay || Phase != EUWLampPhase::Lit || !CycleHandle.IsValid())
	{
		return INDEX_NONE;
	}
	const int32 StartedCycle = ++CycleNumber;
	Phase = EUWLampPhase::Warning;
	WarningStart = GetWorld()->GetTimeSeconds();
	WarningDuration = FMath::Max(Seconds, .01f);
	SetOutput(FMath::Lerp(LitTint, WarningTint, .5f), 1.38f);
	PlayCue(WarningSound, WarningDuration);
	RefreshReading();
	OnPhaseChanged.Broadcast(Phase);
	return StartedCycle;
}

bool AUWFeedingLamp::CutPower(int32 ExpectedCycle)
{
	if (bEndingPlay || Phase != EUWLampPhase::Warning || ExpectedCycle != CycleNumber)
	{
		return false;
	}
	Phase = EUWLampPhase::Blackout;
	SetOutput(WarningTint, 0.f);
	PlayCue(CutoutSound);
	RefreshReading();
	OnPhaseChanged.Broadcast(Phase);
	return !bEndingPlay && Phase == EUWLampPhase::Blackout && ExpectedCycle == CycleNumber;
}

void AUWFeedingLamp::ConsumeInvestigator(AUWInvestigatorCharacter* Investigator, int32 ExpectedCycle)
{
	// A listener may have cancelled this activation or removed the lamp since the snapshot.
	if (!bEndingPlay && Phase == EUWLampPhase::Blackout && ExpectedCycle == CycleNumber)
	{
		auto* Mode = GetWorld()->GetAuthGameMode<AUWGameMode>();
		if (Mode && Mode->ConsumeInvestigator(Investigator))
		{
			OnInvestigatorConsumed.Broadcast(Investigator);
		}
	}
}

void AUWFeedingLamp::Relight()
{
	if (!bEndingPlay && Phase != EUWLampPhase::Lit)
	{
		Phase = EUWLampPhase::Lit;
		Filament->Stop();
		SetOutput(LitTint, 1.f);
		RefreshReading();
		OnPhaseChanged.Broadcast(Phase);
	}
}
