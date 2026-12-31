#if WITH_DEV_AUTOMATION_TESTS

#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "Framework/UWPlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Gameplay/Interaction/UWDoorDefinition.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Sound/SoundBase.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FUWPushTest, "TheUnwrittenRules.Player.DoorPush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 分别在三种固定步长下运行同一批碰撞场景。
void FUWPushTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	for (int32 Rate : {30, 60, 120})
	{
		Names.Add(FString::Printf(TEXT("%dHz"), Rate));
		Commands.Add(FString::FromInt(Rate));
	}
}

// 从实际蓝图生成已落稳的物品，验证推门阻力、碰撞、听觉归属和推后拾取。
bool FUWPushTest::RunTest(const FString& Parameters)
{
	auto* DoorClass = LoadClass<AUWDoor>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Door.BP_Door_C"));
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* PlayerClass = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	auto* ControllerClass = LoadClass<AUWPlayerController>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWPlayerController.BP_UWPlayerController_C"));
	FTestWorldWrapper Test;
	if (!DoorClass || !WatchmanClass || !PlayerClass || !ControllerClass || !Test.CreateTestWorld(EWorldType::Game)) return false;
	auto* World = Test.GetTestWorld();
	if (!World->GetAISystem()) World->CreateAISystem();
	World->GetWorldSettings()->DefaultGameMode = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!Test.BeginPlayInTestWorld()) return false;

	// 在临时世界建立地面及固定墙体。
	auto Block = [World](FVector Center, FVector Extent)
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetWorldLocation(Center);
		Box->RegisterComponent();
		return Actor;
	};
	// 第一组的上层地面在门轴前方 50 厘米结束，后续组在无接缝的平地上测试。
	auto* Ledge = Block(FVector(0, -1950, -10), FVector(2000, 2000, 10));
	Block(FVector(0, 0, -75), FVector(2000, 2000, 10));
	auto* Receiver = Block(FVector(90, 246, 96), FVector(5));
	auto* Ear = NewObject<UAIPerceptionComponent>(Receiver);
	auto* Hearing = NewObject<UAISenseConfig_Hearing>(Ear);
	Hearing->HearingRange = 5000.f;
	Hearing->DetectionByAffiliation.bDetectEnemies = true;
	Hearing->DetectionByAffiliation.bDetectFriendlies = true;
	Hearing->DetectionByAffiliation.bDetectNeutrals = true;
	Ear->ConfigureSense(*Hearing);
	Ear->RegisterComponent();

	auto* Player = World->SpawnActor<AUWInvestigatorCharacter>(PlayerClass, FVector(75, -155, 92), FRotator(0, 90, 0));
	auto* PC = World->SpawnActor<AUWPlayerController>(ControllerClass);
	if (!Player || !Player->InteractionComponent || !PC) return false;
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	auto* Camera = Player->FindComponentByClass<UCameraComponent>();
	if (!Camera) return false;

	const int32 Hz = FCString::Atoi(*Parameters);
	AddInfo(FString::Printf(TEXT("Door physics at %d Hz"), Hz));
	// 准备阶段按相同的模拟时长等待，运动阶段逐帧采样。
	auto Step = [&Test, Hz](int32 Frames)
	{
		const int32 Count = Frames == 1 ? 1 : FMath::RoundToInt(Frames * Hz / 60.f);
		for (int32 I = 0; I < Count; ++I) Test.TickTestWorld(1.f / Hz);
	};

	// 远离台阶布置门，椅子在门后 70 厘米处，约开到 24 度才首次接触。
	auto* ChairClass = LoadClass<AUWPhysicsInteractable>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Chair.BP_Chair_C"));
	if (!ChairClass) return false;
	FAssetCompilingManager::Get().FinishAllCompilation();
	using ERelease = AUWPhysicsInteractable::ERelease;
	using EState = AUWPhysicsInteractable::EDoorPushState;
	for (const auto Mode : {ERelease::Drop, ERelease::Throw, ERelease::Free})
	{
		const FVector Pivot(0, -650, 0);
		const FVector Start = Pivot + FVector(80, 70, 88);
		auto* Door = World->SpawnActor<AUWDoor>(DoorClass, Pivot, FRotator::ZeroRotator);
		auto* Chair = World->SpawnActor<AUWPhysicsInteractable>(ChairClass, Start, FRotator::ZeroRotator);
		if (!Door || !Door->Definition || !Chair || !Chair->Definition) return false;
		Chair->GrabbedBy(Player);
		TestTrue(TEXT("A held chair blocks the door"), Chair->GetDoorPushState(*Door) == EState::Blocked);
		Chair->ReleasedBy(Player, Mode);
		if (Mode == ERelease::Throw) Chair->Mesh->SetPhysicsLinearVelocity(FVector(0, 0, -40));
		if (Mode == ERelease::Free)
		{
			// 构造低速但始终没有支撑的物品，验证门不会无限等待。
			Chair->Mesh->SetEnableGravity(false);
			Chair->Mesh->SetPhysicsLinearVelocity(FVector(0, 0, 6));
		}
		if (!IUWInteractable::Execute_BeginInteraction(Door, Player)) return false;
		IUWInteractable::Execute_CompleteInteraction(Door, Player);
		// 此时门已接触椅子，椅脚仍离地，不能横向施力或穿过椅子。
		Step(12);
		TestTrue(TEXT("No force or crossing before ground contact"),
			Chair->GetActorLocation().Z > 50. && FVector::Dist2D(Start, Chair->GetActorLocation()) < 1.
			&& Door->Angle > 15.f && Door->Angle < 28.f);
		if (Mode == ERelease::Free)
		{
			TestTrue(TEXT("A slow airborne item cannot be pushed"), Door->IsMoving() && Chair->GetDoorPushState(*Door) == EState::Waiting);
			Step(90);
			TestTrue(TEXT("Unresolved contact times out"), !Door->IsMoving() && Door->Angle < 28.f
				&& FVector::Dist2D(Start, Chair->GetActorLocation()) < 1.);
		}
		else if (Mode == ERelease::Throw)
		{
			TestFalse(TEXT("Throw blocks immediately"), Door->IsMoving());
			Step(8);
			TestTrue(TEXT("First bounce still belongs to the throw"), Chair->GetDoorPushState(*Door) == EState::Blocked);
		}
		else
		{
			TestTrue(TEXT("First fast swing is still active"), Door->IsMoving());
			for (int32 I = 0; I < 8 * Hz && Door->IsMoving(); ++I) Step(1);
			TestTrue(TEXT("Same swing pushes the landed chair without a second input"),
				!Door->IsMoving() && FMath::IsNearlyEqual(Door->Angle, Door->Definition->OpenAngle)
				&& FVector::Dist2D(Start, Chair->GetActorLocation()) > 15.);
		}
		Door->Destroy();
		Chair->Destroy();
	}

	// 使用同一扇门的局部坐标布置各组物品，每把椅子间留出两厘米。
	enum class ECase { LedgeDrop, Stone, Mirror, Upright, SlowChair, FastChair, Offset, Reverse, Closing, Jamb, Pair, Wall, Character, WatchSingle, WatchPair, WatchTriple };
	AUWAnomalyCharacter* Watchman = nullptr;
	int32 SingleFrames = 0;
	for (const auto Case : {ECase::LedgeDrop, ECase::Stone, ECase::Mirror, ECase::Upright, ECase::SlowChair, ECase::FastChair, ECase::Offset,
		ECase::Reverse, ECase::Closing, ECase::Jamb, ECase::Pair,
		ECase::Wall, ECase::Character, ECase::WatchSingle, ECase::WatchPair, ECase::WatchTriple})
	{
		const bool bReverse = Case == ECase::Reverse;
		const bool bJamb = Case == ECase::Jamb;
		const bool bClosing = Case == ECase::Closing || bJamb;
		const bool bLedge = Case == ECase::LedgeDrop;
		const bool bOffset = Case == ECase::Offset;
		const bool bStone = Case == ECase::Stone || bLedge;
		const bool bUpright = Case == ECase::Upright;
		const bool bMirror = Case == ECase::Mirror || bUpright;
		const bool bSlow = bStone || Case == ECase::Mirror || Case == ECase::SlowChair;
		const bool bAI = Case == ECase::WatchSingle || Case == ECase::WatchPair || Case == ECase::WatchTriple;
		const int32 Count = Case == ECase::WatchTriple ? 3 : Case == ECase::WatchPair || Case == ECase::Pair ? 2 : 1;
		const TCHAR* Id = bStone ? TEXT("Stone") : bMirror ? TEXT("Mirror") : TEXT("Chair");
		const FString Label = FString::Printf(TEXT("%s %s x%d%s"), bAI ? TEXT("AI") : bSlow ? TEXT("Slow") : TEXT("Fast"),
			Id, Count, bLedge ? TEXT(" ledge") : bOffset ? TEXT(" offset") : bReverse ? TEXT(" reversed") : bJamb ? TEXT(" jamb") : bClosing ? TEXT(" closing") : Case == ECase::Wall ? TEXT(" at wall") : Case == ECase::Character ? TEXT(" at character") : TEXT(""));
		const FString Path = FString::Printf(TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_%s.BP_%s_C"), Id, Id);
		auto* ItemClass = LoadClass<AUWPhysicsInteractable>(nullptr, *Path);
		auto* Door = World->SpawnActor<AUWDoor>(DoorClass, FVector::ZeroVector, FRotator::ZeroRotator);
		if (!ItemClass || !Door || !Door->Definition) return false;
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (bReverse)
		{
			Door->bReverseSwing = true;
			Player->SetActorLocation(FVector(75, 155, 92), false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (bClosing)
		{
			if (!IUWInteractable::Execute_BeginInteraction(Door, Player)) return false;
			IUWInteractable::Execute_CompleteInteraction(Door, Player);
			Step(60);
			TestTrue(TEXT("Open fully before placing furniture on the closing side"), Door->IsPassable());
		}
		TArray<AUWPhysicsInteractable*> Items;
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector Start = bJamb ? FVector(25, 90, 48) : bClosing ? FVector(56, 27, 48) : bOffset ? FVector(105, 34, 48)
				: FVector(90, bReverse ? -28 : 28 + 44 * I, bUpright ? 30.5 : bStone || bMirror ? 8 : 48);
			// 竖镜正对门板，偏心椅让椅腿先于椅面中线接触门扇。
			const FRotator Rotation(Case == ECase::Mirror ? 90.f : 0.f, bUpright ? 90.f : bOffset ? 15.f : 0.f, 0.f);
			auto* Item = World->SpawnActor<AUWPhysicsInteractable>(ItemClass, Start, Rotation);
			if (!Item || !Item->Definition || !Item->Mesh) return false;
			Items.Add(Item);
		}
		AActor* Stop = nullptr;
		if (Case == ECase::Wall) Stop = Block(FVector(80, 65, 55), FVector(110, 8, 55));
		if (Case == ECase::Character)
		{
			Stop = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(90, 102, 95), FRotator::ZeroRotator);
			if (!Stop) return false;
			// 将胶囊前缘放在椅背后约八厘米，与靠墙用例匹配。
			Stop->SetActorLocation(FVector(90, 57. + Stop->GetSimpleCollisionRadius(), 95), false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (bAI && !Watchman)
		{
			Watchman = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, FVector(90, -172, 115), FRotator(0, 90, 0));
			if (!Watchman || !Watchman->AnomalyDefinition) return false;
		}

		Step(110);
		const auto* Config = Items[0]->Definition.Get();
		TestTrue(Label + TEXT(" configured"), Config->bPushable && Config->PushResistance > 0.f && Config->MaxPushSpeed > 0.f
			&& (bStone || (Config->ScrapeSound && Config->ScrapeLoudness > 0.f)));
		const FVector StopStart = Stop ? Stop->GetActorLocation() : FVector::ZeroVector;
		TArray<FVector> StartPositions;
		for (auto* Item : Items)
		{
			if (!TestFalse(Label + TEXT(" settles before contact"), Item->Mesh->IsSimulatingPhysics())) return false;
			if (bUpright) TestTrue(TEXT("Mirror starts upright before the fast push"), Item->GetActorUpVector().Z > .95);
			StartPositions.Add(Item->GetActorLocation());
		}

		APawn* Source = bAI ? static_cast<APawn*>(Watchman) : static_cast<APawn*>(Player);
		Ear->ForgetActor(Source);
		if (bAI)
		{
			Door->RequestPassage(Watchman);
		}
		else
		{
			if (!TestTrue(Label + TEXT(" begin"), IUWInteractable::Execute_BeginInteraction(Door, Player))) return false;
			if (bSlow) IUWInteractable::Execute_UpdateInteraction(Door, Player, 1.f);
			else IUWInteractable::Execute_CompleteInteraction(Door, Player);
		}

		const FQuat StartRotation = Items[0]->GetActorQuat();
		const FVector PanelExtent = Door->Panel->GetScaledBoxExtent();
		const FCollisionShape MidPlane = FCollisionShape::MakeBox(FVector(PanelExtent.X - 1., .1, PanelExtent.Z - 1.));
		int32 MidPlaneFrames = 0;
		int32 LongestOverlap = 0;
		int32 SimulatedFrames = 0;
		double TurnDegrees = 0.;
		double PeakSpeed = 0.;
		double PawnDrift = 0.;
		double FallSpeed = 0.;
		bool bCrossed = false;
		TArray<FVector> PreviousLocal;
		for (auto* Item : Items) PreviousLocal.Add(Door->Panel->GetComponentTransform().InverseTransformPositionNoScale(Item->GetActorLocation()));
		// 按真实姿态与速度采样，单帧的棱角接触容差不视作穿门。
		auto Observe = [&]()
		{
			const FTransform PanelPose = Door->Panel->GetComponentTransform();
			bool bOverlap = false;
			bool bSimulating = false;
			for (int32 I = 0; I < Items.Num(); ++I)
			{
				auto* Item = Items[I];
				const FVector Local = PanelPose.InverseTransformPositionNoScale(Item->GetActorLocation());
				// 穿过门板平面的瞬间必须位于门板内，绕过自由端后回到背面不算穿透。
				const FVector Prev = PreviousLocal[I];
				if ((Local.Y < 0.) != (Prev.Y < 0.))
				{
					const FVector Crossing = FMath::Lerp(Prev, Local, Prev.Y / (Prev.Y - Local.Y));
					bCrossed |= FMath::Abs(Crossing.X) < PanelExtent.X && FMath::Abs(Crossing.Z) < PanelExtent.Z;
				}
				PreviousLocal[I] = Local;
				bOverlap |= Item->Mesh->OverlapComponent(PanelPose.GetLocation(), PanelPose.GetRotation(), MidPlane);
				if (!Item->Mesh->IsSimulatingPhysics()) continue;
				bSimulating = true;
				const FVector Velocity = Item->Mesh->GetPhysicsLinearVelocity();
				PeakSpeed = FMath::Max(PeakSpeed, Velocity.Size2D());
				FallSpeed = FMath::Max(FallSpeed, -Velocity.Z);
			}
			MidPlaneFrames = bOverlap ? MidPlaneFrames + 1 : 0;
			LongestOverlap = FMath::Max(LongestOverlap, MidPlaneFrames);
			if (Stop) PawnDrift = FMath::Max(PawnDrift, FVector::Dist2D(StopStart, Stop->GetActorLocation()));
			if (bSimulating && Door->IsMoving())
			{
				++SimulatedFrames;
				TurnDegrees = FMath::Max(TurnDegrees, FMath::RadiansToDegrees(StartRotation.AngularDistance(Items[0]->GetActorQuat())));
			}
			return bSimulating;
		};
		int32 Scrapes = 0;
		int32 Frames = 0;
		for (; Frames < 8 * Hz && (Door->IsMoving() || Frames < 10); ++Frames)
		{
			Step(1);
			Observe();
			const auto* Info = Ear->GetActorInfo(*Source);
			const auto HearingId = UAISense::GetSenseID<UAISense_Hearing>();
			if (!Info || !Info->LastSensedStimuli.IsValidIndex(HearingId)) continue;
			const auto& Stimulus = Info->LastSensedStimuli[HearingId];
			if (Stimulus.Tag == UWGameplayTags::Noise::Interaction::Scrape.GetTag().GetTagName())
			{
				++Scrapes;
				TestTrue(Label + TEXT(" scrape originates at furniture"),
					Items.ContainsByPredicate(
						// 任一参与接触的家具都可成为摩擦声源。
						[&Stimulus](const AUWPhysicsInteractable* Item)
						{
							return FVector::Dist2D(Stimulus.StimulusLocation, Item->GetActorLocation()) < 20.;
						}));
			}
			Ear->ForgetActor(Source);
		}
		if (bSlow) IUWInteractable::Execute_CompleteInteraction(Door, Player);
		// 停手后等待刚体自然落稳，最多六秒，期间仍检查穿透和速度。
		for (int32 I = 0; I < 6 * Hz; ++I)
		{
			Step(1);
			if (!Observe() && I >= 30) break;
		}
		for (auto* Item : Items)
		{
			TestTrue(Label + TEXT(" settles as a solid support"),
				!Item->Mesh->IsSimulatingPhysics() && Item->Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
		}
		TestTrue(Label + TEXT(" no crossing or sustained panel penetration"), !bCrossed && LongestOverlap <= 2);
		TestTrue(Label + TEXT(" no horizontal launch"), PeakSpeed <= Config->MaxPushSpeed * 1.5 + 30.);
		if (bOffset) TestTrue(TEXT("Off-center contact turns the chair during the push"), TurnDegrees > 1.);
		if (bLedge)
		{
			const FVector End = Items[0]->GetActorLocation();
			TestTrue(TEXT("A stone pushed off the step falls onto the lower floor"),
				FallSpeed > 100. && End.Y > 50. && FMath::IsNearlyEqual(StartPositions[0].Z - End.Z, 65., 3.));
		}
		if (bUpright)
		{
			TestTrue(TEXT("A fast push tips an upright mirror"), FMath::Abs(Items[0]->GetActorUpVector().Z) < .3);
		}
		if (Case == ECase::WatchSingle) SingleFrames = Frames;
		if (Case == ECase::WatchPair)
		{
			TestTrue(TEXT("Two chairs slow the same Watchman more than one"), Frames > SingleFrames + Hz / 6);
		}
		const bool bMoves = bStone || bMirror || bReverse || bClosing || bOffset || Case == ECase::FastChair
			|| Case == ECase::WatchSingle || Case == ECase::WatchPair;
		const double Lead = FVector::Dist2D(StartPositions[0], Items[0]->GetActorLocation());
		const double Tail = FVector::Dist2D(StartPositions.Last(), Items.Last()->GetActorLocation());
		AddInfo(FString::Printf(TEXT("%s angle=%.1f frames=%d scrape=%d first=%.1f last=%.1f"), *Label, Door->Angle, Frames, Scrapes, Lead, Tail));
		AddInfo(FString::Printf(TEXT("%s physics=%d turn=%.1f speed=%.1f fall=%.1f overlaps=%d crossed=%d drift=%.2f"),
			*Label, SimulatedFrames, TurnDegrees, PeakSpeed, FallSpeed, LongestOverlap, bCrossed, PawnDrift));
		TestTrue(Label + TEXT(" reaches expected opening and stops"), Door->IsPassable() == (bMoves && !bClosing) && !Door->IsMoving());
		if (bJamb)
		{
			TestTrue(TEXT("Furniture trapped against the latch jamb stops closing"), Door->Angle > 0.f && Door->Angle < 70.f && Lead > 15.);
		}
		else if (bMoves)
		{
			TestTrue(Label + TEXT(" completes the full swing"), FMath::IsNearlyEqual(Door->Angle, bClosing ? 0.f : Door->Definition->OpenAngle));
			TestTrue(Label + TEXT(" moves under physics during opening"), SimulatedFrames > 0 && PeakSpeed > 1.);
			if (!bUpright) TestTrue(Label + TEXT(" moves entire chain"), Lead > 15. && Tail > 5.);
			if (!bStone) TestTrue(Label + TEXT(" sends scrape through hearing"), Scrapes > 0 && Scrapes < Frames / 5);
			if (bAI || Case == ECase::FastChair)
			{
				TestTrue(Label + TEXT(" resistance slows the opening"), Frames > Door->Definition->OpenAngle / Door->Definition->FastSpeed * Hz + 1);
			}
		}
		else
		{
			TestTrue(Label + TEXT(" cannot slide past obstruction"), Door->Angle < 20.f && Lead < 16.);
			if (Count > 1) TestTrue(Label + TEXT(" overloaded chain holds"), Tail < 1.);
			if (Case == ECase::Character)
			{
				TestTrue(TEXT("Furniture cannot move a pawn"), PawnDrift < 1.);
				Items[0]->Destroy();
				Items.Reset();
				const float Before = Door->Angle;
				Door->RequestPassage(Player);
				for (int32 I = 0; I < Hz + 5; ++I)
				{
					Step(1);
					PawnDrift = FMath::Max(PawnDrift, FVector::Dist2D(StopStart, Stop->GetActorLocation()));
				}
				TestTrue(TEXT("The bare panel also stops at the pawn"),
					Door->Angle > Before && !Door->IsPassable() && !Door->IsMoving()
					&& PawnDrift < 1.);
			}
			if (bAI) TestTrue(TEXT("The barricade remains blocked on retry"),
				Door->RequestPassage(Watchman) == EUWDoorPassageResult::Blocked && !Door->IsMoving());
		}
		Door->Destroy();
		if (Stop) Stop->Destroy();
		if (bReverse) Player->SetActorLocation(FVector(75, -155, 92), false, nullptr, ETeleportType::TeleportPhysics);
		if (bLedge)
		{
			Ledge->Destroy();
			Block(FVector(0, 0, -10), FVector(2000, 2000, 10));
		}
		if (Case == ECase::Stone)
		{
			// 清理门后在石头新位置按下真正的调查员交互输入。
			const FVector At = Items[0]->GetActorLocation();
			Player->SetActorLocation(FVector(At.X - 95, At.Y, 92), false, nullptr, ETeleportType::TeleportPhysics);
			Step(8);
			PC->SetControlRotation((At - Camera->GetComponentLocation()).Rotation());
			const auto Interact = UWGameplayTags::Input::Interact.GetTag();
			Player->SetAbilityInput(Interact, true);
			Player->SetAbilityInput(Interact, false);
			Step(10);
			TestTrue(TEXT("A pushed stone can be picked up"), Player->InteractionComponent->GetHeldItem() == Items[0]);
			Player->InteractionComponent->OnStopRequested.ExecuteIfBound(true);
			Player->SetActorLocation(FVector(75, -155, 92), false, nullptr, ETeleportType::TeleportPhysics);
		}
		for (auto* Item : Items) Item->Destroy();
		if (Case == ECase::Character) Player->SetActorLocation(FVector(780, -800, 92), false, nullptr, ETeleportType::TeleportPhysics);
	}
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
