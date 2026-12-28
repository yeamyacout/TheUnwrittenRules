#include "Anomalies/StreetLamp/UWFeedingLamp.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/Pawn.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Sound/SoundBase.h"

namespace UW::Lamp
{
	constexpr float Height = 345.f;
	constexpr float PavingTolerance = 15.f;
}

UUWFeedingLamp::UUWFeedingLamp()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UUWFeedingLamp* UUWFeedingLamp::FindLamp(const AActor* Actor)
{
	return IsValid(Actor) ? Actor->FindComponentByClass<UUWFeedingLamp>() : nullptr;
}

TSubclassOf<UUWFeedingLampAbility> UUWFeedingLamp::GetFeedingAbility() const
{
	const AActor* Owner = GetOwner();
	if (const auto* ASC = IsValid(Owner) ? Owner->FindComponentByClass<UAbilitySystemComponent>() : nullptr)
	{
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->IsA<UUWFeedingLampAbility>() && !Spec.PendingRemove)
			{
				return Spec.Ability->GetClass();
			}
		}
	}
	return nullptr;
}

bool UUWFeedingLamp::HasFixture() const
{
	return IsValid(Fixture) && IsValid(Proximity) && IsValid(Beam) && IsValid(Halo) && IsValid(Filament);
}

void UUWFeedingLamp::ConfigureFixture(UStaticMeshComponent* LampMesh, UBoxComponent* Sensor,
	USpotLightComponent* LightPool, UPointLightComponent* Glow, UAudioComponent* Audio)
{
	Fixture = LampMesh;
	Proximity = Sensor;
	Beam = LightPool;
	Halo = Glow;
	Filament = Audio;
	if (!HasFixture())
	{
		return;
	}
	const float HalfHeight = (UW::Lamp::Height + UW::Lamp::PavingTolerance) * .5f;
	Proximity->SetRelativeLocation(FVector(0, 0, UW::Lamp::Height - HalfHeight));
	Proximity->SetBoxExtent(FVector(Radius, Radius, HalfHeight));
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Radius, UW::Lamp::Height));
	Beam->SetOuterConeAngle(Angle + 1.f);
	Beam->SetInnerConeAngle(Angle - 1.f);
	SetOutput(LitTint, 1.f);
}

void UUWFeedingLamp::BeginPlay()
{
	Super::BeginPlay();
	bEndingPlay = false;
	LastBoard.Reset();
	LastInvestigator.Reset();
	Phase = EUWLampPhase::Lit;
	CycleNumber = 0;
	auto* Pawn = Cast<APawn>(GetOwner());
	if (!ensureMsgf(Pawn && HasFixture(), TEXT("Wire the lamp fixture in %s's construction script"), *GetNameSafe(GetOwner())))
	{
		return;
	}
	SetOutput(LitTint, 1.f);
	if (Pawn->HasAuthority())
	{
		Pawn->OnActorBeginOverlap.AddUniqueDynamic(this, &ThisClass::WakeForPawn);
		Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::ControllerChanged);
		SetComponentTickEnabled(true);
	}
}

void UUWFeedingLamp::ControllerChanged(APawn* Pawn, AController* Previous, AController* Current)
{
	LastBoard.Reset();
	if (Previous && !bEndingPlay)
	{
		// Leave unrelated passive abilities running when only the controller changes.
		auto* ASC = Pawn->FindComponentByClass<UAbilitySystemComponent>();
		const auto FeedingClass = GetFeedingAbility();
		if (ASC && FeedingClass)
		{
			ASC->CancelAbility(FeedingClass.GetDefaultObject());
		}
	}
	SetComponentTickEnabled(Current != nullptr && !bEndingPlay);
}

void UUWFeedingLamp::EndPlay(const EEndPlayReason::Type Reason)
{
	bEndingPlay = true;
	if (auto* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->OnActorBeginOverlap.RemoveDynamic(this, &ThisClass::WakeForPawn);
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::ControllerChanged);
	}
	SetComponentTickEnabled(false);
	if (IsValid(Filament))
	{
		Filament->Stop();
	}
	Super::EndPlay(Reason);
}

void UUWFeedingLamp::WakeForPawn(AActor* Overlapped, AActor* Other)
{
	if (!bEndingPlay && GetOwner<APawn>()->GetController() && Other && Other->IsA<AUWInvestigatorCharacter>())
	{
		SetComponentTickEnabled(true);
	}
}

bool UUWFeedingLamp::IsInLightPool(FVector Location) const
{
	const FVector Local = GetOwner()->GetActorTransform().InverseTransformPosition(Location);
	return Local.Z >= -UW::Lamp::PavingTolerance && Local.Z < UW::Lamp::Height
		&& Local.SizeSquared2D() <= FMath::Square(Radius);
}

bool UUWFeedingLamp::CollectOccupants(TArray<AUWInvestigatorCharacter*>& Out) const
{
	if (!IsValid(Proximity))
	{
		return false;
	}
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

bool UUWFeedingLamp::HasInvestigatorInLight() const
{
	return !SnapshotLightPool().IsEmpty();
}

TArray<AUWInvestigatorCharacter*> UUWFeedingLamp::SnapshotLightPool() const
{
	TArray<AUWInvestigatorCharacter*> Occupants;
	CollectOccupants(Occupants);
	return Occupants;
}

void UUWFeedingLamp::PublishReading(AUWInvestigatorCharacter* Investigator)
{
	auto* AI = Cast<AAIController>(GetOwner<APawn>()->GetController());
	UBlackboardComponent* Board = AI ? AI->GetBlackboardComponent() : nullptr;
	if (!Board || bEndingPlay)
	{
		return;
	}
	if (LastBoard.Get() == Board && LastPhase == Phase && !LastInvestigator.IsStale()
		&& LastInvestigator.Get() == Investigator)
	{
		return;
	}
	const auto Ability = GetFeedingAbility();
	if (!Ability)
	{
		return; // A child Blueprint may intentionally remove the feeding grant.
	}
	LastBoard = Board;
	LastPhase = Phase;
	LastInvestigator = Investigator;
	OnReadingChanged.Broadcast(Board, Investigator, Phase, FMath::Max(.1f, Ability.GetDefaultObject()->BlackoutSeconds));
}

void UUWFeedingLamp::RefreshReading()
{
	// The box only wakes the precise circle test. No decision or ability activation happens here.
	TArray<AUWInvestigatorCharacter*> Occupants;
	const bool bNearby = CollectOccupants(Occupants);
	SetComponentTickEnabled(bNearby || Phase == EUWLampPhase::Warning);
	PublishReading(Occupants.IsEmpty() ? nullptr : Occupants[0]);
}

void UUWFeedingLamp::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority() || bEndingPlay || !HasFixture())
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

void UUWFeedingLamp::SetOutput(const FLinearColor& Tint, float Strength)
{
	Beam->SetLightColor(Tint);
	Halo->SetLightColor(Tint);
	Beam->SetIntensity(BeamCandelas * Strength);
	Halo->SetIntensity(Phase == EUWLampPhase::Warning
		? WarningSpillCandelas * (.42f + .58f * Strength) : 70.f * Strength);
	const FLinearColor Glow = Tint * (12.f * Strength);
	Fixture->SetCustomPrimitiveDataVector4(0, FVector4(Glow.R, Glow.G, Glow.B, 1.f));
}

void UUWFeedingLamp::PlayCue(USoundBase* Sound, float Duration)
{
	Filament->Stop();
	if (Sound)
	{
		Filament->SetSound(Sound);
		Filament->SetPitchMultiplier(Duration > 0.f ? FMath::Clamp(Sound->GetDuration() / Duration, .5f, 2.f) : 1.f);
		Filament->Play();
	}
}

int32 UUWFeedingLamp::StartWarning(float Seconds)
{
	if (bEndingPlay || Phase != EUWLampPhase::Lit || !HasFixture())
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

bool UUWFeedingLamp::CutPower(int32 ExpectedCycle)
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

void UUWFeedingLamp::ConsumeInvestigator(AUWInvestigatorCharacter* Investigator, int32 ExpectedCycle)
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

void UUWFeedingLamp::Relight()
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
