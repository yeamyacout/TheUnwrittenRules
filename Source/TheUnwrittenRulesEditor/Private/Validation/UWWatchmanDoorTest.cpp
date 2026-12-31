#if WITH_DEV_AUTOMATION_TESTS

#include "UWWatchmanNavigation.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "AssetCompilingManager.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Navigation/PathFollowingComponent.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanDoorTest, "TheUnwrittenRules.Anomalies.Watchman.Doors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 从行为树发起真实巡逻，在临时导航场地验证开门、推椅续行、临时占用后恢复、上锁及门扇被挡后的绕路。
bool FUWWatchmanDoorTest::RunTest(const FString& Parameters)
{
	auto* DoorClass = LoadClass<AUWDoor>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Door.BP_Door_C"));
	auto* ChairClass = LoadClass<AUWPhysicsInteractable>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Chair.BP_Chair_C"));
	auto* RouteClass = LoadClass<AUWPatrolRoute>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_PatrolRoute.BP_PatrolRoute_C"));
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!DoorClass || !ChairClass || !RouteClass || !WatchmanClass || !ModeClass)
	{
		AddError(TEXT("Door navigation needs the real door, chair, route, Watchman and game mode Blueprints"));
		return false;
	}

	for (const FString& Scenario : {FString(TEXT("Open")), FString(TEXT("Busy")), FString(TEXT("PushChair")),
		FString(TEXT("Locked")), FString(TEXT("Blocked"))})
	{
		FTestWorldWrapper Test;
		if (!Test.CreateTestWorld(EWorldType::Game)) return false;
		auto* World = Test.GetTestWorld();
		if (!World->GetAISystem()) World->CreateAISystem();
		auto* Door = World->SpawnActor<AUWDoor>(DoorClass, FVector(-11, 365, 0), FRotator(0, 90, 0));
		if (!TestNotNull(TEXT("Door on the wall"), Door) || !BuildWatchmanNavigation(*this, World, true)) return false;
		AUWPhysicsInteractable* Chair = nullptr;
		if (Scenario == TEXT("PushChair"))
		{
			// 门向世界负 X 转开，椅子落在门扇与等候位置之间，沿门轴侧让出巡逻通道。
			const FVector At = Door->GetActorTransform().TransformPosition(FVector(58, 30, 48));
			Chair = World->SpawnActor<AUWPhysicsInteractable>(ChairClass, At, FRotator::ZeroRotator);
			if (!Chair || !Chair->Mesh) return false;
			Chair->Mesh->SetCanEverAffectNavigation(false);
		}
		if (Scenario == TEXT("Blocked"))
		{
			// 在静态网格生成后放置实心障碍，验证运行时被挡也会重新选路。
			auto* Obstacle = World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Obstacle);
			Obstacle->SetRootComponent(Box);
			Box->InitBoxExtent(FVector(16, 18, 55));
			Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			Box->SetCanEverAffectNavigation(false);
			Box->SetWorldLocation(FVector(-88, 440, 55));
			Box->RegisterComponent();
		}

		const FVector Goal(460, 430, 0);
		auto* Route = World->SpawnActor<AUWPatrolRoute>(RouteClass, Goal, FRotator::ZeroRotator);
		auto* Body = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, FVector(-460, 430, 115), FRotator::ZeroRotator);
		auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
		if (!Route || !Route->Route || !Rule) return false;
		Route->Route->SetSplinePoints({FVector::ZeroVector, FVector(240, 0, 0)}, ESplineCoordinateSpace::Local);
		Rule->PatrolRoute = Route;
		World->GetWorldSettings()->DefaultGameMode = ModeClass;
		World->SpawnActor<APlayerStart>(FVector(840, -580, 100), FRotator::ZeroRotator);
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (!Test.BeginPlayInTestWorld())
		{
			Test.ForwardErrorMessages(this);
			return false;
		}
		if (Scenario == TEXT("Locked")) Door->SetLocked(true);
		auto* AI = Cast<AUWWatchmanAIController>(Body->GetController());
		if (!TestNotNull(TEXT("Active Watchman controller"), AI)) return false;
		auto* Follower = AI->GetPathFollowingComponent();
		if (!TestNotNull(TEXT("Path following"), Follower)) return false;

		// 用无碰撞的 Pawn 暂时占用门，不额外引入脚步声或实体阻挡。
		APawn* OperatorPawn = nullptr;
		if (Scenario == TEXT("Busy"))
		{
			OperatorPawn = World->SpawnActor<APawn>();
			if (!OperatorPawn || !TestTrue(TEXT("A different pawn reserves the door"),
				IUWInteractable::Execute_BeginInteraction(Door, OperatorPawn))) return false;
		}

		FAIRequestID PausedRequest;
		TOptional<FVector> SettledAt;
		bool bInvestigated = false;
		int32 BusyFrames = 0;
		bool bResumedOriginalMove = false;
		bool bWaited = false;
		bool bStartedOpening = false;
		double MaxDeviation = 0.;
		for (int32 I = 0; I < 600 && Rule->State != EUWWatchmanState::Listen; ++I)
		{
			Test.TickTestWorld(1.f / 30.f);
			const auto Status = Follower->GetStatus();
			if (Chair)
			{
				if (!SettledAt.IsSet() && Door->Angle == 0.f && !Chair->Mesh->IsSimulatingPhysics())
					SettledAt = Chair->GetActorLocation();
				if (!bWaited && Status == EPathFollowingStatus::Paused)
					PausedRequest = Follower->GetCurrentRequestId();
				bInvestigated |= Rule->State == EUWWatchmanState::Investigate || Rule->State == EUWWatchmanState::InvestigateListen;
			}
			bWaited |= Status == EPathFollowingStatus::Paused;
			bStartedOpening |= Door->IsMoving() && Door->Angle > 0.f;
			MaxDeviation = FMath::Max(MaxDeviation, FMath::Abs(Body->GetActorLocation().Y - Goal.Y));
			// 让被占用的门保持几次行为树刷新，再释放并检查是否沿用原移动请求。
			if (OperatorPawn && Status == EPathFollowingStatus::Paused)
			{
				if (BusyFrames == 0) PausedRequest = Follower->GetCurrentRequestId();
				if (++BusyFrames == 9)
				{
					TestTrue(TEXT("The Watchman waits without taking over the door"),
						!Door->IsMoving() && Door->Angle == 0.f && PausedRequest.IsEquivalent(Follower->GetCurrentRequestId()));
					IUWInteractable::Execute_CancelInteraction(Door, OperatorPawn);
					OperatorPawn = nullptr;
				}
			}
			if (!OperatorPawn && Status == EPathFollowingStatus::Moving && Door->IsPassable())
			{
				bResumedOriginalMove |= PausedRequest.IsEquivalent(Follower->GetCurrentRequestId());
			}
		}
		const double Remaining = FVector::Dist2D(Goal, Body->GetActorLocation());
		AddInfo(FString::Printf(TEXT("Watchman door %s: wait=%d angle=%.1f resumed=%d deviation=%.1f remaining=%.1f"),
			*Scenario, bWaited, Door->Angle, bResumedOriginalMove, MaxDeviation, Remaining));
		TestTrue(Scenario + TEXT(": the patrol arrives at the original stop"),
			Remaining < 100. && Rule->State == EUWWatchmanState::Listen);
		if (Chair || Scenario == TEXT("Open") || Scenario == TEXT("Busy"))
		{
			TestTrue(Scenario + TEXT(": waits for the leaf then uses the opening"), bWaited && Door->IsPassable() && MaxDeviation < 65.);
			if (Chair)
			{
				const double Travel = SettledAt.IsSet() ? FVector::Dist2D(SettledAt.GetValue(), Chair->GetActorLocation()) : 0.;
				AddInfo(FString::Printf(TEXT("Watchman pushed chair %.1f cm, investigated=%d"), Travel, bInvestigated));
				TestTrue(TEXT("The leaf slides a settled chair out of the way"), Travel > 30.);
				TestTrue(TEXT("Own scraping does not replace the patrol move"), !bInvestigated && bResumedOriginalMove);
			}
			if (Scenario == TEXT("Busy"))
			{
				TestTrue(TEXT("After release the same patrol move resumes"), BusyFrames == 9 && bResumedOriginalMove);
			}
		}
		else
		{
			TestTrue(Scenario + TEXT(": goes around the wall without passing through the door"),
				MaxDeviation > 195. && !Door->IsPassable() && !Door->IsMoving());
			if (Scenario == TEXT("Blocked"))
			{
				TestTrue(TEXT("The leaf starts opening then stops partway against the obstacle"),
					bStartedOpening && Door->Angle > 0.f && !Door->IsLocked());
			}
			else
			{
				TestTrue(TEXT("The locked door stays shut"), Door->IsLocked() && !bStartedOpening && Door->Angle == 0.f);
			}
		}
		// 比较同一落点在开门和关门时能否改变真实的听觉决策。
		if (Scenario == TEXT("Blocked"))
		{
			Rule->Hear(Door, Door->GetDoorwayCenter(), .75f, UWGameplayTags::Noise::Door::Bolt.GetTag().GetTagName());
			TestTrue(TEXT("Bolting prompts investigation, not a violation"), Rule->State == EUWWatchmanState::Investigate);
		}
		else
		{
			const FVector Origin(-230, 430, 80);
			Rule->Hear(Route, Origin, .8f, UWGameplayTags::Noise::Interaction::Impact.GetTag().GetTagName());
			if (Scenario == TEXT("Locked"))
			{
				TestTrue(TEXT("A closed door muffles the remote impact"), Rule->State == EUWWatchmanState::Listen);
				TestTrue(TEXT("No breaking or operating the bolt"),
					Door->RequestPassage(Body) == EUWDoorPassageResult::Blocked && !Door->CanUseBolt(Body) && Door->IsLocked());
				Rule->Hear(Door, Door->GetDoorwayCenter(), 1.f, UWGameplayTags::Noise::Door::Knock.GetTag().GetTagName());
				TestTrue(TEXT("Knocking leads to investigation, not a violation"), Rule->State == EUWWatchmanState::Investigate);
			}
			else
			{
				TestTrue(TEXT("The same impact carries through an open doorway"), Rule->State == EUWWatchmanState::Investigate);
			}
		}
		Test.ForwardErrorMessages(this);
	}
	return !HasAnyErrors();
}

#endif
