#include "Anomalies/UWFeedingLamp.h"

#include "AbilitySystemComponent.h"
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
	if (Phase == EUWLampPhase::Lit && Other && Other->IsA<AUWInvestigatorCharacter>())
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

void AUWFeedingLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Phase == EUWLampPhase::Lit)
	{
		// The box is only a wake-up volume. Sample the circle until the last nearby pawn leaves.
		TArray<AUWInvestigatorCharacter*> Occupants;
		if (!CollectOccupants(Occupants))
		{
			SetActorTickEnabled(false);
		}
		else if (!Occupants.IsEmpty())
		{
			Abilities->TryActivateAbility(CycleHandle);
		}
	}
	else if (Phase == EUWLampPhase::Warning)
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

void AUWFeedingLamp::StartWarning(float Seconds)
{
	++CycleNumber;
	Phase = EUWLampPhase::Warning;
	WarningStart = GetWorld()->GetTimeSeconds();
	WarningDuration = Seconds;
	SetActorTickEnabled(true);
	SetOutput(FMath::Lerp(LitTint, WarningTint, .5f), 1.38f);
	PlayCue(WarningSound, Seconds);
	OnPhaseChanged.Broadcast(Phase);
}

void AUWFeedingLamp::Blackout()
{
	// Snapshot at the deadline, not on entry. A retreat or last-moment re-entry changes the result.
	TArray<AUWInvestigatorCharacter*> Victims;
	CollectOccupants(Victims);
	const int32 ResolvedCycle = CycleNumber;
	Phase = EUWLampPhase::Blackout;
	SetActorTickEnabled(false);
	SetOutput(WarningTint, 0.f);
	PlayCue(CutoutSound);
	OnPhaseChanged.Broadcast(Phase);
	for (AUWInvestigatorCharacter* Victim : Victims)
	{
		// A Blueprint listener may have cancelled the ability or removed this lamp.
		if (!IsValid(this) || bEndingPlay || ResolvedCycle != CycleNumber || Phase != EUWLampPhase::Blackout)
		{
			return;
		}
		auto* Mode = GetWorld()->GetAuthGameMode<AUWGameMode>();
		if (Mode && Mode->ConsumeInvestigator(Victim))
		{
			OnInvestigatorConsumed.Broadcast(Victim);
		}
	}
}

void AUWFeedingLamp::Relight()
{
	if (Phase != EUWLampPhase::Lit)
	{
		Phase = EUWLampPhase::Lit;
		Filament->Stop();
		SetOutput(LitTint, 1.f);
		SetActorTickEnabled(true);
		OnPhaseChanged.Broadcast(Phase);
	}
}
