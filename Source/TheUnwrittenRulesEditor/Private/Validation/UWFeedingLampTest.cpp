#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "Anomalies/AI/Tasks/UWBTTask_WaitForSignal.h"
#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "Anomalies/StreetLamp/UWFeedingLamp.h"
#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/UWGameMode.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWFeedingLampTest, "TheUnwrittenRules.Anomalies.FeedingLamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 验证路灯感知、吞噬、复亮和调查员重生流程。
bool FUWFeedingLampTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Test;
	if (!Test.CreateTestWorld(EWorldType::Game))
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	// The isolated game world has no AI system by default.
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!TestNotNull(TEXT("Game mode Blueprint"), ModeClass))
	{
		return false;
	}
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(0, 0, 100), FRotator::ZeroRotator);
	const FVector Centre(1500, 0, 0);
	// 开局前直接放置两盏灯，模拟关卡中手动摆放的蓝图实例。
	auto* LampClass = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Blueprints/BP_FeedingLamp.BP_FeedingLamp_C"));
	if (!TestNotNull(TEXT("Feeding lamp Blueprint"), LampClass))
	{
		return false;
	}
	constexpr float Separation = 1200.f;
	auto* Actor = World->SpawnActor<AUWAnomalyPawn>(LampClass, Centre, FRotator::ZeroRotator);
	auto* OtherActor = World->SpawnActor<AUWAnomalyPawn>(LampClass, Centre + FVector(Separation, 0, 0),
		FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("First placed lamp"), Actor) || !TestNotNull(TEXT("Second placed lamp"), OtherActor))
	{
		return false;
	}
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	TArray<AUWAnomalyPawn*> Lamps;
	for (TActorIterator<AUWAnomalyPawn> It(World); It; ++It)
	{
		if (UUWFeedingLamp::FindLamp(*It))
		{
			Lamps.Add(*It);
		}
	}
	if (!TestEqual(TEXT("Only the two placed lamps exist at startup"), Lamps.Num(), 2)
		|| !TestTrue(TEXT("Both placed lamps are preserved"), Lamps.Contains(Actor) && Lamps.Contains(OtherActor)))
	{
		return false;
	}
	auto* Lamp = UUWFeedingLamp::FindLamp(Actor);
	auto* ASC = Actor->GetAbilitySystemComponent();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	if (!TestNotNull(TEXT("Lamp fixture component"), Lamp->Fixture.Get())
		|| !TestNotNull(TEXT("Fixture"), Lamp->Fixture->GetStaticMesh().Get())
		|| !TestNotNull(TEXT("Ability class"), Lamp->GetFeedingAbility().Get())
		|| !TestNotNull(TEXT("Warning sound"), Lamp->WarningSound.Get())
		|| !TestNotNull(TEXT("Cutout sound"), Lamp->CutoutSound.Get())
		|| !TestNotNull(TEXT("The actual town game mode"), Mode))
	{
		return false;
	}
	const auto* ParentBP = Actor->GetClass()->GetSuperClass();
	TestEqual(TEXT("Lamp directly inherits the shared Blueprint"), ParentBP->GetFName(), FName(TEXT("BP_AnomalyPawn_C")));
	if (!TestNotNull(TEXT("Lamp has an explicit definition"), Actor->AnomalyDefinition.Get()))
	{
		return false;
	}
	TestTrue(TEXT("Feeding is a normal manual grant"), Actor->AnomalyDefinition->AnomalySetup.InitialAbilities.ContainsByPredicate(
		// 检查吞噬能力是否由行为树手动触发。
		[Lamp](const FUWAbilityGrant& Row) { return Row.Ability == Lamp->GetFeedingAbility() && !Row.bActivateOnSpawn; }));
	const auto* Timing = Lamp->GetFeedingAbility().GetDefaultObject();
	const FGameplayTag Busy = UWGameplayTags::State::Anomaly::FeedingLamp::Active;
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
	// 将测试调查员移到相对路灯中心的指定位置。
	auto Move = [&](float X)
	{
		Player->SetActorLocation(Centre + FVector(X, 0, 92), false, nullptr, ETeleportType::TeleportPhysics);
	};
	// 分帧推进测试世界的模拟时间。
	auto Advance = [&](float Seconds)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Seconds * 60.f));
		for (int32 N = 0; N < Steps; ++N)
		{
			Test.TickTestWorld(Seconds / Steps);
		}
	};

	Advance(.04f);
	auto* AI = Cast<AAIController>(Actor->GetController());
	auto* Tree = AI ? Cast<UBehaviorTreeComponent>(AI->GetBrainComponent()) : nullptr;
	auto* Board = AI ? AI->GetBlackboardComponent() : nullptr;
	if (!TestNotNull(TEXT("Lamp AI controller"), AI)
		|| !TestNotNull(TEXT("Controller runs a behavior tree"), Tree)
		|| !TestNotNull(TEXT("Lamp blackboard initialized"), Board)
		|| !TestTrue(TEXT("Active BT asset"), Tree->IsRunning() && Tree->GetRootTree()))
	{
		return false;
	}
	UBehaviorTree* Asset = Tree->GetRootTree();
	TestTrue(TEXT("The controller used the configured tree"), Actor->AnomalyDefinition->AnomalySetup.BehaviorTree == Asset);
	TestEqual(TEXT("Authored behavior tree"), Asset->GetFName(), FName(TEXT("BT_FeedingLamp")));
	TestTrue(TEXT("Behavior tree has an editable graph"), Asset->BTGraph && !Asset->BTGraph->Nodes.IsEmpty());
	// 检查蓝图是否包含有节点的事件图。
	auto HasEventGraph = [](const UClass* Class)
	{
		const auto* BP = Cast<UBlueprint>(Class->ClassGeneratedBy);
		// 判断事件图是否存在且包含节点。
		return BP && BP->UbergraphPages.ContainsByPredicate([](const UEdGraph* Graph)
		{
			return Graph && !Graph->Nodes.IsEmpty();
		});
	};
	TestTrue(TEXT("Controller runs from a Blueprint graph"), HasEventGraph(AI->GetClass()));
	TestTrue(TEXT("Lamp publishes from a Blueprint graph"), HasEventGraph(Actor->GetClass()));
	TestTrue(TEXT("Ability has an editable event graph"), HasEventGraph(Lamp->GetFeedingAbility().Get()));
	TestTrue(TEXT("Per-controller blackboard"), Board->GetBlackboardAsset()
		&& Board->GetBlackboardAsset() == Asset->BlackboardAsset);
	TestTrue(TEXT("Blackboard has no recovery timer"), Board->GetKeyID(TEXT("BlackoutSeconds")) == FBlackboard::InvalidKey);
	TestTrue(TEXT("Sleeps without polling"), Tree->GetActiveNode() && Tree->GetActiveNode()->IsA<UUWBTTask_WaitForSignal>());

	// The sensor alone must never activate GAS, even with the investigator inside.
	Tree->StopTree(EBTStopMode::Forced);
	Move(0);
	Advance(.16f);
	TestTrue(TEXT("Disabling the tree stops attacks, not perception"),
		Board->GetValueAsObject(TEXT("Target")) == Player && Lamp->CycleNumber == 0
		&& !ASC->HasMatchingGameplayTag(Busy));
	Move(-R - 100.f);
	Advance(.06f);
	Tree->StartTree(*Asset);
	Advance(.06f);
	Move(-R - 5.f);
	Advance(.06f);
	TestTrue(TEXT("Touching with capsule only is safe"), Lamp->CycleNumber == 0);
	Move(-R + 5.f);
	Advance(.05f);
	TestTrue(TEXT("Blackboard target and live warning branch"), Board->GetValueAsObject(TEXT("Target")) == Player
		&& Board->GetValueAsEnum(TEXT("Phase")) == uint8(EUWLampPhase::Warning)
		&& Tree->GetActiveNode() && Tree->GetActiveNode()->IsA<UUWBTTask_WaitForSignal>());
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
	TestFalse(TEXT("GAS rejects a second activation"), ASC->TryActivateAbilityByClass(Lamp->GetFeedingAbility()));
	Move(-R - 70.f);
	Advance(Timing->WarningSeconds - .29f);
	TestTrue(TEXT("Blackboard cleared on exit, tree waits for the active ability"),
		!Board->GetValueAsObject(TEXT("Target"))
		&& Board->GetValueAsEnum(TEXT("Phase")) == uint8(EUWLampPhase::Blackout)
		&& Tree->GetActiveNode() && Tree->GetActiveNode()->IsA<UUWBTTask_WaitForSignal>()
		&& ASC->HasMatchingGameplayTag(Busy));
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

	TestEqual(TEXT("Cancellation did not use a stale target"), Lamp->CycleNumber, 2);
	// 两盏灯错时启动，停止第一棵树不应影响任一能力的熄灯倒计时。
	auto* Other = UUWFeedingLamp::FindLamp(OtherActor);
	auto* OtherAI = Other ? Cast<AAIController>(OtherActor->GetController()) : nullptr;
	if (!TestNotNull(TEXT("Second lamp controller"), OtherAI)
		|| !TestTrue(TEXT("Lamps have distinct brains and blackboards"), OtherAI != AI
			&& OtherAI->GetBlackboardComponent() && OtherAI->GetBlackboardComponent() != Board
			&& OtherAI->GetBrainComponent() && OtherAI->GetBrainComponent() != Tree))
	{
		return false;
	}
	Move(0);
	Advance(.45f);
	Move(Separation);
	Advance(.15f);
	TestTrue(TEXT("Independent overlapping warnings"), Lamp->Phase == EUWLampPhase::Warning
		&& Other->Phase == EUWLampPhase::Warning && Other->CycleNumber == 1);
	Move(-R - 100.f);
	Tree->StopTree(EBTStopMode::Forced);
	Advance(Timing->WarningSeconds + Timing->BlackoutSeconds - .4f);
	TestTrue(TEXT("Each ability recovers independently even with the first tree stopped"), Lamp->Phase == EUWLampPhase::Lit
		&& !ASC->HasMatchingGameplayTag(Busy) && Other->Phase == EUWLampPhase::Blackout
		&& OtherActor->GetAbilitySystemComponent()->HasMatchingGameplayTag(Busy) && !Player->IsConsumed());
	Tree->StartTree(*Asset);
	OtherActor->GetAbilitySystemComponent()->CancelAllAbilities();
	Advance(.08f);
	TestTrue(TEXT("Cancelling the ability ends its blackout immediately"), Other->Phase == EUWLampPhase::Lit
		&& !OtherActor->GetAbilitySystemComponent()->HasMatchingGameplayTag(Busy));
	Move(Separation);
	Advance(.12f);
	TestTrue(TEXT("New warning before controller detaches"), Other->Phase == EUWLampPhase::Warning);
	OtherAI->UnPossess();
	Advance(.08f);
	TestTrue(TEXT("Detaching the AI cancels the ability"), Other->Phase == EUWLampPhase::Lit
		&& !OtherActor->GetAbilitySystemComponent()->HasMatchingGameplayTag(Busy));
	OtherAI->Possess(OtherActor);
	Advance(.12f);
	TestTrue(TEXT("Repossessing a lamp starts a fresh cycle for the current occupant"),
		Other->Phase == EUWLampPhase::Warning && Other->CycleNumber == 3
		&& OtherActor->GetAbilitySystemComponent()->HasMatchingGameplayTag(Busy));
	OtherActor->Destroy();

	// Force an early phase change while the warning task is still alive.
	Move(0);
	Advance(.12f);
	TestTrue(TEXT("Warning before early relight"), Lamp->Phase == EUWLampPhase::Warning);
	Move(-R - 100.f);
	Advance(.06f);
	Lamp->Relight();
	Advance(Timing->WarningSeconds + .08f);
	TestTrue(TEXT("Invalidated deadline cancels without leaving GAS busy"), Lamp->Phase == EUWLampPhase::Lit
		&& !ASC->HasMatchingGameplayTag(Busy) && !Player->IsConsumed());

	Move(0);
	Advance(Timing->WarningSeconds + .08f);
	TestTrue(TEXT("Staying is lethal"), Lamp->Phase == EUWLampPhase::Blackout && Player->IsConsumed()
		&& !Player->IsActorTickEnabled() && !Player->GetActorEnableCollision());
	TestFalse(TEXT("One death per investigator"), Mode->ConsumeInvestigator(Player));
	Actor->Destroy();
	Advance(1.7f);
	auto* Next = Cast<AUWInvestigatorCharacter>(Controller->GetPawn());
	TestTrue(TEXT("A new investigator can play even after the lamp is gone"), Next && Next != Player
		&& !Next->IsConsumed() && Next->GetStaminaFraction() == 1.f && Controller->GetViewTarget() == Next);
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
