#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "AbilitySystemComponent.h"
#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "Framework/UWPlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Gameplay/Interaction/UWDoorBoltComponent.h"
#include "Gameplay/Interaction/UWDoorDefinition.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWDoorTest, "TheUnwrittenRules.Player.Doors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 通过真实交互能力验证门的快慢操作、碰撞、门锁、声音归属与透声。
bool FUWDoorTest::RunTest(const FString& Parameters)
{
	const auto Interact = UWGameplayTags::Input::Interact.GetTag();
	auto* DoorClass = LoadClass<AUWDoor>(nullptr, TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Door.BP_Door_C"));
	auto* ChairClass = LoadClass<AUWPhysicsInteractable>(nullptr, TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Chair.BP_Chair_C"));
	if (!DoorClass || !ChairClass) return false;
	auto* PlayerClass = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	auto* ControllerClass = LoadClass<AUWPlayerController>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWPlayerController.BP_UWPlayerController_C"));
	FTestWorldWrapper Test;
	if (!PlayerClass || !ControllerClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Missing investigator, controller or temporary game world"));
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	if (!World->GetAISystem()) World->CreateAISystem();
	World->GetWorldSettings()->DefaultGameMode = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}

	// 构建独立地面和遮挡物。
	auto Block = [World](FVector Location, FVector Extent)
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Shape);
		Shape->InitBoxExtent(Extent);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->SetWorldLocation(Location);
		Shape->RegisterComponent();
		return Actor;
	};
	Block(FVector(0,0,-10),FVector(3000,12000,10));

	auto* Wall = Block(FVector(0,380,100), FVector(10,10,10));
	auto* Ear = NewObject<UAIPerceptionComponent>(Wall);
	auto* Hearing = NewObject<UAISenseConfig_Hearing>(Ear);
	Hearing->HearingRange = 4000.f;
	Hearing->DetectionByAffiliation.bDetectEnemies = true;
	Hearing->DetectionByAffiliation.bDetectFriendlies = true;
	Hearing->DetectionByAffiliation.bDetectNeutrals = true;
	Ear->ConfigureSense(*Hearing);
	Ear->RegisterComponent();


	auto* Player = World->SpawnActor<AUWInvestigatorCharacter>(PlayerClass, FVector(0,0,92), FRotator(0,90,0));
	auto* PC = World->SpawnActor<AUWPlayerController>(ControllerClass);
	auto* Door = World->SpawnActor<AUWDoor>(DoorClass, FVector(-65,150,0), FRotator::ZeroRotator);
	if (!Player || !PC || !Door || !Door->Definition || !Player->InteractionComponent) return false;
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	auto* Camera = Player->FindComponentByClass<UCameraComponent>();
	auto* Carry = Player->InteractionComponent.Get();
	if (!Camera) return false;
	FAssetCompilingManager::Get().FinishAllCompilation();
	const auto* Data = Door->Definition.Get();
	TestTrue(TEXT("Door cue definitions"), Data->Fast.Sound && Data->Slow.Sound && Data->Knock.Sound
		&& Data->Impact.Sound && Data->Locked.Sound && Data->Attenuation);
	TArray<FName> Heard;
	// 真实听觉事件必须使用门的身份，不得记到玩家名下。
	auto Step = [&](int32 Frames)
	{
		for (int32 I = 0; I < Frames; ++I)
		{
			Test.TickTestWorld(1.f / 60.f);
			if (const auto* Info = Ear->GetActorInfo(*Door))
			{
				const auto ID = UAISense::GetSenseID<UAISense_Hearing>();
				if (Info->LastSensedStimuli.IsValidIndex(ID))
				{
					Heard.Add(Info->LastSensedStimuli[ID].Tag);
					Ear->ForgetActor(Door);
				}
			}
		}
	};
	// 瞄准门板中部，按下与释放均走原角色输入标签。
	auto Aim = [&]()
	{
		PC->SetControlRotation((Door->Panel->GetComponentLocation() - Camera->GetComponentLocation()).Rotation());
	};
	// 轻按交互并等待门转动结束。
	auto Tap = [&]()
	{
		Aim();
		Player->SetAbilityInput(Interact, true);
		Player->SetAbilityInput(Interact, false);
		Step(60);
	};
	// 从同一对相对位置测试门缝的透声。
	auto Through = [&]()
	{
		return UUWNoiseLibrary::DoorTransmission(Player, FVector(0,0,80), FVector(0,300,100));
	};
	Step(18);
	Aim();
	const float Closed = Through();
	TestTrue(TEXT("Closed portal damps sound"), FMath::IsNearlyEqual(Closed,Data->ClosedTransmission));
	auto* SecondDoor = World->SpawnActor<AUWDoor>(DoorClass, FVector(-65, 690, 0), FRotator::ZeroRotator);
	if (!SecondDoor) return false;
	TestTrue(TEXT("Two closed doors compound their attenuation"), FMath::IsNearlyEqual(Closed * Closed,
		UUWNoiseLibrary::DoorTransmission(Player, FVector(0,0,80), FVector(0,800,80))));
	SecondDoor->Destroy();
	TestEqual(TEXT("Same side is unaffected"), UUWNoiseLibrary::DoorTransmission(Player, FVector(0,0,90),FVector(0,120,90)),1.f);
	TestTrue(TEXT("Closed door blocks visibility"), World->LineTraceTestByChannel(FVector(0,90,120),FVector(0,270,120),ECC_Visibility));
	auto* Screen = Block(FVector(0,85,125),FVector(150,5,115));
	TestFalse(TEXT("Cannot knock through a wall"), Carry->SecondaryInteraction());
	Screen->Destroy();
	const auto UnlockedOption = IUWInteractable::Execute_QueryInteraction(Door, Player);
	TestTrue(TEXT("The door advertises both interactions"), UnlockedOption.bShowPrimaryKey
		&& UnlockedOption.bTapOrHold && !UnlockedOption.SecondaryPrompt.IsEmpty());
	TestTrue(TEXT("Knock without opening"), Carry->SecondaryInteraction());
	TestFalse(TEXT("Debounce knocks"), Carry->SecondaryInteraction());
	Step(20);
	TestTrue(TEXT("Door is the knock source"), Heard.Contains(UWGameplayTags::Noise::Door::Knock.GetTag().GetTagName()) && Door->Angle == 0.f);
	Door->SetLocked(true);
	const auto LockedOption = IUWInteractable::Execute_QueryInteraction(Door, Player);
	TestTrue(TEXT("Locked status still permits knocking"), !LockedOption.bShowPrimaryKey
		&& !LockedOption.SecondaryPrompt.IsEmpty() && Carry->SecondaryInteraction());
	Step(20);
	Tap();
	TestTrue(TEXT("Locked feedback and no rotation"), Door->Angle == 0.f && Heard.Contains(UWGameplayTags::Noise::Door::Locked.GetTag().GetTagName()));
	// 直接按调查员的交互标签，检验准星命中部件时不会同时开门。
	auto UseBolt = [&](AUWDoor* Target, int32 HoldFrames = 0)
	{
		const FVector Point = Target->BoltInteraction->GetComponentLocation();
		PC->SetControlRotation((Point - Camera->GetComponentLocation()).Rotation());
		Player->SetAbilityInput(Interact, true);
		Step(HoldFrames);
		Player->SetAbilityInput(Interact, false);
	};
	// 将调查员放在门的一侧，等待摄像机和碰撞同步。
	auto Stand = [&](const FVector& Location, float Yaw)
	{
		Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(FRotator(0, Yaw, 0));
		Step(10);
	};
	const FName BoltTag = UWGameplayTags::Noise::Door::Bolt.GetTag().GetTagName();
	TestTrue(TEXT("Door assembly uses configured bolt assets"), Data->BoltLock.Sound && Data->BoltUnlock.Sound
		&& Door->BoltBase->GetStaticMesh() && Door->BoltSlide->GetStaticMesh() && Door->BoltKeeper->GetStaticMesh()
		&& Door->BoltBase->GetAttachParent() == Door->Hinge && Door->BoltKeeper->GetAttachParent() == Door->GetRootComponent());
	TestTrue(TEXT("A locked door presents no outside bolt"),
		!Door->CanUseBolt(Player) && Door->BoltSlide->GetRelativeLocation().X == 9.);
	UseBolt(Door);
	Step(24);
	TestTrue(TEXT("Aiming through the panel cannot unlock it"), Door->IsLocked() && !Heard.Contains(BoltTag));
	Stand(FVector(44, 300, 92), -90.f);
	auto* Shield = Block(FVector(44, 225, 125), FVector(100, 5, 110));
	UseBolt(Door);
	Step(4);
	TestTrue(TEXT("Cannot reach the inside bolt through a wall"), Door->IsLocked());
	Shield->Destroy();
	Stand(FVector(44, 480, 92), -90.f);
	UseBolt(Door);
	Step(4);
	TestTrue(TEXT("Cannot reach a distant bolt"), Door->IsLocked());
	Stand(FVector(44, 300, 92), -90.f);
	const int32 Half = FMath::Max(1, FMath::FloorToInt(Data->BoltDuration * 30.f));
	TestTrue(TEXT("Unlock is offered on the inside"), Door->CanUseBolt(Player)
		&& !IUWInteractable::Execute_QueryInteraction(Door->BoltInteraction, Player).Prompt.IsEmpty());
	UseBolt(Door);
	Step(Half);
	auto* Visitor = World->SpawnActor<APawn>();
	if (!Visitor) return false;
	TestTrue(TEXT("A passage request waits during real bolt retraction"),
		Door->RequestPassage(Visitor) == EUWDoorPassageResult::Waiting);
	const double Midpoint = Door->BoltSlide->GetRelativeLocation().X;
	TestTrue(TEXT("Unlock slides while the leaf stays shut"), Midpoint > 0. && Midpoint < 9.
		&& !Door->IsLocked() && Door->Angle == 0.f && !Door->IsMoving() && !Door->CanUseBolt(Player));
	UseBolt(Door);
	Step(Half + 10);
	AddInfo(FString::Printf(TEXT("Bolt end X=%.12g cm, locked=%d, leaf %.5f, sound count=%d"),
		Door->BoltSlide->GetRelativeLocation().X, Door->IsLocked(), Door->Angle, int32(Algo::Count(Heard, BoltTag))));
	TestFalse(TEXT("Repeated input during travel leaves the bolt retracted"), Door->IsLocked());
	TestEqual(TEXT("Unlock leaves the panel shut"), Door->Angle, 0.f);
	TestEqual(TEXT("Retracted bolt at its start"), Door->BoltSlide->GetRelativeLocation().X, 0., 0.0001);
	TestEqual(TEXT("One sound from the door"), int32(Algo::Count(Heard, BoltTag)), 1);
	UseBolt(Door, 2 * Half + 30);
	TestTrue(TEXT("Holding E on the bolt locks exactly once"), Door->IsLocked() && Door->Angle == 0.f
		&& FMath::IsNearlyEqual(Door->BoltSlide->GetRelativeLocation().X, 9., 0.0001) && int32(Algo::Count(Heard, BoltTag)) == 2 && !Carry->GetInteractionTarget());
	Tap();
	TestTrue(TEXT("The panel cannot open a bolted door"), Door->IsLocked() && Door->Angle == 0.f);
	UseBolt(Door);
	Step(2 * Half + 10);
	TestTrue(TEXT("Inside bolt retracts without opening"), !Door->IsLocked() && Door->Angle == 0.f && !Door->IsActorTickEnabled());
	AddInfo(FString::Printf(TEXT("Bolt: mid-stroke %.2f cm, %d attributed sounds"), Midpoint, int32(Algo::Count(Heard, BoltTag))));
	Stand(FVector(0, 0, 92), 90.f);
	Aim();
	Player->SetAbilityInput(Interact, true);
	Step(6);
	TestEqual(TEXT("Wait for tap or hold"), Door->Angle,0.f);
	PC->SetControlRotation(FRotator(0,45,0));
	Step(44);
	Player->SetAbilityInput(Interact, false);
	const float GapAngle = Door->Angle;
	Step(10);
	const float Gap = Through();
	TestTrue(TEXT("Long press stops at release even after looking away"), GapAngle > 4.f && GapAngle < 40.f
		&& FMath::IsNearlyEqual(GapAngle,Door->Angle) && !Door->IsMoving());
	TestTrue(TEXT("Cracking the door increases acoustic transmission"), Gap > Closed && Gap < 1.f);
	Stand(FVector(10, 320, 92), -90.f);
	UseBolt(Door);
	Step(10);
	TestTrue(TEXT("A partly open door cannot be bolted"), !Door->IsLocked() && Door->Angle == GapAngle);
	Stand(FVector(0, 0, 92), 90.f);
	Tap();
	TestEqual(TEXT("Reverses at the crack"),Door->Angle,0.f);
	Tap();
	AddInfo(FString::Printf(TEXT("Door transmission closed %.2f, gap %.1f deg %.2f, open %.2f"),Closed,GapAngle,Gap,Through()));
	TestTrue(TEXT("Tap fully opens and clears the sightline"), Door->IsPassable() && Through() > .99f
		&& !World->LineTraceTestByChannel(FVector(0,90,120),FVector(0,270,120),ECC_Visibility));
	Tap();
	TestTrue(TEXT("Fast close sends impact"), Door->Angle == 0.f && Heard.Contains(UWGameplayTags::Noise::Door::Impact.GetTag().GetTagName()));
	Tap();
	Heard.Reset();
	Aim();
	Player->SetAbilityInput(Interact, true);
	Step(48);
	const float PartialClose = Door->Angle;
	Step(FMath::CeilToInt(Data->OpenAngle / Data->SlowSpeed * 60.f));
	Player->SetAbilityInput(Interact, false);
	TestTrue(TEXT("Slow close progresses and closes without slamming"), PartialClose < Data->OpenAngle && PartialClose > 0.f
		&& Door->Angle == 0.f && !Heard.Contains(UWGameplayTags::Noise::Door::Impact.GetTag().GetTagName()));
	auto* Chair = World->SpawnActor<AUWPhysicsInteractable>(ChairClass,FVector(3,224,50),FRotator::ZeroRotator);
	if (!Chair || !Chair->Definition) return false;
	// 这把椅子只用于验证固定障碍，不改动木椅数据资产。
	Chair->Definition = DuplicateObject<UUWPhysicsItemDefinition>(Chair->Definition.Get(), Chair);
	Chair->Definition->bPushable = false;
	Step(130);
	Tap();
	const float StoppedAngle = Door->Angle;
	Step(10);
	TestTrue(TEXT("A non-pushable chair stops the rotating leaf partway"), !Chair->Mesh->IsSimulatingPhysics()
		&& StoppedAngle > 0.f && Door->Angle == StoppedAngle && !Door->IsMoving() && !Door->IsPassable());
	TestTrue(TEXT("A blocked leaf does not restart on repeated requests"),
		Door->RequestPassage(Visitor) == EUWDoorPassageResult::Blocked && !Door->IsMoving());
	Chair->Destroy();
	TestTrue(TEXT("Removing the obstruction allows another attempt"),
		Door->RequestPassage(Visitor) == EUWDoorPassageResult::Waiting && Door->IsMoving());
	Step(60);
	TestTrue(TEXT("The unobstructed opening now permits passage"),
		Door->RequestPassage(Visitor) == EUWDoorPassageResult::Passable);
	Tap();
	Aim();
	Player->SetAbilityInput(Interact, true);
	Step(30);
	Player->SetActorLocation(FVector(0,-450,92), false, nullptr, ETeleportType::TeleportPhysics);
	Step(4);
	Player->SetAbilityInput(Interact, false);
	const float Interrupted = Door->Angle;
	Step(10);
	TestTrue(TEXT("Walking away interrupts movement without auto-opening"), Interrupted > 0.f
		&& Interrupted == Door->Angle && !Door->IsMoving() && !Carry->GetInteractionTarget() && !Carry->SecondaryInteraction());
	// 独立验证旋转过的门、门栓反面、剧情锁和无锁实例。
	const FTransform Pose(FRotator(0, 90, 0), FVector(720, 0, 0));
	for (const auto Type : { EUWDoorLockType::InsideBolt, EUWDoorLockType::External, EUWDoorLockType::None })
	{
		auto* Other = World->SpawnActorDeferred<AUWDoor>(DoorClass, Pose);
		if (!Other) return false;
		Other->LockType = Type;
		Other->bReverseBoltSide = true;
		Other->bLocked = true;
		Other->FinishSpawning(Pose);
		Stand(FVector(855, 109, 92), 180.f);
		if (Type == EUWDoorLockType::InsideBolt)
		{
			TestTrue(TEXT("Reversed inside faces local negative Y"), Other->CanUseBolt(Player)
				&& Other->BoltInteraction->GetComponentLocation().X > Pose.GetLocation().X);
			UseBolt(Other);
			Step(2 * Half + 10);
			TestTrue(TEXT("Rotated, reversed bolt works"), !Other->IsLocked() && Other->Angle == 0.f);
		}
		else
		{
			TestTrue(TEXT("No latch for external or unlocked-only doors"), !Other->BoltBase->GetStaticMesh()
				&& !Other->BoltInteraction->IsCollisionEnabled() && !Other->CanUseBolt(Player));
			Other->SetLocked(true);
			TestTrue(TEXT("Only external mode accepts a scripted lock"), Other->IsLocked() == (Type == EUWDoorLockType::External));
			Other->SetLocked(false);
			TestFalse(TEXT("Scripted reset"), Other->IsLocked());
		}
		Other->Destroy();
	}
	// 门向远离调查员的一侧打开，门栓朝向玩家，分别验证两种持有方式。
	Door->Destroy();
	const FTransform CarryPose(FRotator::ZeroRotator, FVector(1000, 0, 0));
	auto* ASC = Player->GetAbilitySystemComponent();
	for (const TCHAR* Name : {TEXT("Stone"), TEXT("Chair"), TEXT("Mirror")})
	{
		const FString Path = FString::Printf(TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_%s.BP_%s_C"), Name, Name);
		auto* ItemClass = LoadClass<AUWPhysicsInteractable>(nullptr, *Path);
		Door = World->SpawnActorDeferred<AUWDoor>(DoorClass, CarryPose);
		if (!Door || !ItemClass) return false;
		Door->bReverseBoltSide = true;
		Door->FinishSpawning(CarryPose);
		Stand(FVector(1065, -165, 92), 90.f);
		auto* Item = World->SpawnActor<AUWPhysicsInteractable>(ItemClass, Camera->GetComponentLocation() + FVector(0, 105, 0), FRotator(0, 90, 0));
		if (!Item || !Item->Definition) return false;
		Player->SetAbilityInput(Interact, true);
		Player->SetAbilityInput(Interact, false);
		Step(45);
		const FString Label(Name);
		const bool bOneHand = !Item->Definition->bTwoHanded;
		if (!TestTrue(Label + TEXT(" pickup ends interaction but keeps carrying"), Carry->GetHeldItem() == Item
			&& !Carry->GetInteractionTarget() && ASC->HasMatchingGameplayTag(UWGameplayTags::State::Investigator::Holding)
			&& !ASC->HasMatchingGameplayTag(UWGameplayTags::State::Investigator::Interacting))) return false;
		TestTrue(Label + TEXT(" bolt requires a free hand"), Door->CanUseBolt(Player) == bOneHand);
		UseBolt(Door);
		Step(30);
		TestTrue(Label + TEXT(" bolt use keeps the item"), Door->IsLocked() == bOneHand && Carry->GetHeldItem() == Item);
		if (bOneHand)
		{
			UseBolt(Door);
			Step(30);
		}
		Aim();
		Player->SetAbilityInput(Interact, true);
		Step(36);
		TestTrue(Label + TEXT(" simultaneous hold and carry"), Carry->GetHeldItem() == Item && Carry->GetInteractionTarget() == Door
			&& Door->Angle > 0.f && Door->Angle < 30.f && Door->IsMoving());
		Player->SetAbilityInput(Interact, false);
		Step(6);
		TestTrue(Label + TEXT(" releasing E only stops door"), !Door->IsMoving() && Carry->GetHeldItem() == Item);
		Tap();
		TestTrue(Label + TEXT(" fast close"), Door->Angle == 0.f && Carry->GetHeldItem() == Item);
		Tap();
		TestTrue(Label + TEXT(" fast open"), Door->IsPassable() && Carry->GetHeldItem() == Item);
		// 门全开后改瞄准靠近门轴的一侧，保持在交互范围内。
		const FVector Point = Door->Panel->GetComponentTransform().TransformPosition(FVector(-40, 0, 0));
		PC->SetControlRotation((Point - Camera->GetComponentLocation()).Rotation());
		Player->SetAbilityInput(Interact, true);
		Step(36);
		TestTrue(Label + TEXT(" slow close"), Door->IsMoving() && Door->Angle < Data->OpenAngle && Carry->GetHeldItem() == Item);
		Player->SetAbilityInput(Interact, false);
		Heard.Reset();
		TestTrue(Label + TEXT(" right button releases item"), Carry->SecondaryInteraction());
		Step(25);
		TestTrue(Label + TEXT(" drop never knocks"), !Carry->GetHeldItem() && !Heard.Contains(UWGameplayTags::Noise::Door::Knock.GetTag().GetTagName()));
		Item->Destroy();
		Door->Destroy();
	}
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
