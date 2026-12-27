#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Anomalies/UWFeedingLamp.h"
#include "Anomalies/UWFeedingLampAbility.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWFeedingLampTest, "TheUnwrittenRules.Anomalies.FeedingLamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FUWFeedingLampTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Test;
	if (!Test.CreateTestWorld(EWorldType::Game))
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!TestNotNull(TEXT("Game mode Blueprint"), ModeClass))
	{
		return false;
	}
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(0, 0, 100), FRotator::ZeroRotator);
	const FVector Centre(1500, 0, 0);
	auto* Anchor = World->SpawnActor<ATargetPoint>(Centre, FRotator::ZeroRotator);
	Anchor->Tags.Add(TEXT("UW.Lamp"));
	World->SpawnActor<ATargetPoint>(FVector(3000, 0, 0), FRotator::ZeroRotator);
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	TArray<AUWFeedingLamp*> Lamps;
	for (TActorIterator<AUWFeedingLamp> It(World); It; ++It)
	{
		Lamps.Add(*It);
	}
	if (!TestEqual(TEXT("Only the marked lamp spawned"), Lamps.Num(), 1))
	{
		return false;
	}
	auto* Lamp = Lamps[0];
	auto* ASC = Lamp->GetAbilitySystemComponent();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	if (!TestNotNull(TEXT("Fixture"), Lamp->Fixture->GetStaticMesh().Get())
		|| !TestNotNull(TEXT("Ability class"), Lamp->FeedingAbility.Get())
		|| !TestNotNull(TEXT("Warning sound"), Lamp->WarningSound.Get())
		|| !TestNotNull(TEXT("Cutout sound"), Lamp->CutoutSound.Get())
		|| !TestNotNull(TEXT("The actual town game mode"), Mode))
	{
		return false;
	}
	const auto* Timing = Lamp->FeedingAbility.GetDefaultObject();
	const FGameplayTag Busy = FGameplayTag::RequestGameplayTag(TEXT("State.Anomaly.FeedingLamp.Active"));
	const float R = Lamp->Radius;
	TestTrue(TEXT("Boundary included"), Lamp->IsInLightPool(Centre + FVector(-R, 0, 92)));
	TestFalse(TEXT("Box corner excluded"), Lamp->IsInLightPool(Centre + FVector(.8f*R, .8f*R, 92)));
	TestFalse(TEXT("Above lamp excluded"), Lamp->IsInLightPool(Centre + FVector(0, 0, 500)));

	auto* Controller = World->SpawnActor<APlayerController>();
	Mode->RestartPlayer(Controller);
	auto* Player = Cast<AUWInvestigatorCharacter>(Controller->GetPawn());
	if (!TestNotNull(TEXT("Investigator"), Player))
	{
		return false;
	}
	Player->GetCharacterMovement()->DisableMovement();
	auto Move = [&](float X)
	{
		Player->SetActorLocation(Centre + FVector(X, 0, 92), false, nullptr, ETeleportType::TeleportPhysics);
	};
	auto Advance = [&](float Seconds)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Seconds * 60.f));
		for (int32 N = 0; N < Steps; ++N)
		{
			Test.TickTestWorld(Seconds / Steps);
		}
	};

	Advance(.04f);
	Move(-R - 5.f);
	Advance(.06f);
	TestTrue(TEXT("Touching with capsule only is safe"), Lamp->CycleNumber == 0);
	Move(-R + 5.f);
	Advance(.05f);
	if (!TestTrue(TEXT("Crossing starts one active warning"), Lamp->Phase == EUWLampPhase::Warning
		&& Lamp->CycleNumber == 1 && ASC->HasMatchingGameplayTag(Busy)))
	{
		return false;
	}
	for (int32 N = 0; N < 6; ++N)
	{
		Move(N % 2 == 0 ? -R - 100.f : -R + 1.f);
		Advance(.055f);
	}
	TestFalse(TEXT("GAS rejects a second activation"), ASC->TryActivateAbilityByClass(Lamp->FeedingAbility));
	Move(-R - 70.f);
	Advance(Timing->WarningSeconds - .29f);
	TestTrue(TEXT("Leaving saves the player without prolonging the warning"), Lamp->CycleNumber == 1
		&& Lamp->Phase == EUWLampPhase::Blackout && Lamp->Beam->Intensity == 0 && !Player->IsConsumed());
	Move(0);
	Advance(Timing->BlackoutSeconds * .2f);
	TestTrue(TEXT("Darkness cannot start a second cycle"), Lamp->CycleNumber == 1 && !Player->IsConsumed());
	Advance(Timing->BlackoutSeconds * .8f);
	TestTrue(TEXT("Occupied pool rearms once"), Lamp->Phase == EUWLampPhase::Warning && Lamp->CycleNumber == 2);
	ASC->CancelAllAbilities();
	Move(-R - 90.f);
	Advance(Timing->WarningSeconds + .15f);
	TestTrue(TEXT("Cancellation clears tasks and restores light"), Lamp->Phase == EUWLampPhase::Lit
		&& !ASC->HasMatchingGameplayTag(Busy) && Lamp->Beam->Intensity > 0 && !Player->IsConsumed());

	Move(0);
	Advance(Timing->WarningSeconds + .08f);
	TestTrue(TEXT("Staying is lethal"), Lamp->Phase == EUWLampPhase::Blackout && Player->IsConsumed()
		&& !Player->IsActorTickEnabled() && !Player->GetActorEnableCollision());
	TestFalse(TEXT("One death per investigator"), Mode->ConsumeInvestigator(Player));
	Lamp->Destroy();
	Advance(1.7f);
	auto* Next = Cast<AUWInvestigatorCharacter>(Controller->GetPawn());
	TestTrue(TEXT("A new investigator can play even after the lamp is gone"), Next && Next != Player
		&& !Next->IsConsumed() && Next->GetStaminaFraction() == 1.f && Controller->GetViewTarget() == Next);
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
