#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "../InvestigatorPoseSearch.h"
#include "AssetCompilingManager.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UWInteractionTestTarget.h"
#include "Framework/UWPlayerController.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "Gameplay/Interaction/UWPhysicsItemDefinition.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/Data/UWInvestigatorDefinition.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWInteractionTest, "TheUnwrittenRules.Player.Interaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 用真实蓝图、能力、物理场景和听觉检查拿放、投掷、手部姿势及中断。
bool FUWInteractionTest::RunTest(const FString& Parameters)
{
	namespace Input = UWGameplayTags::Input;
	namespace State = UWGameplayTags::State::Investigator;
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

	// 临时墙体限定撞击落点，避免依赖测试地图或预埋的听者。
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
	auto* Wall = Block(FVector(340,0,160),FVector(10,500,160));
	// 使用相同听力的近远两个听者，区分物品传播半径和听者自身的上限。
	auto AddEar = [](AActor* Owner)
	{
		auto* Listener = NewObject<UAIPerceptionComponent>(Owner);
		auto* Hearing = NewObject<UAISenseConfig_Hearing>(Listener);
		Hearing->HearingRange = 4000.f;
		Hearing->DetectionByAffiliation.bDetectEnemies = true;
		Hearing->DetectionByAffiliation.bDetectFriendlies = true;
		Hearing->DetectionByAffiliation.bDetectNeutrals = true;
		Listener->ConfigureSense(*Hearing);
		Listener->RegisterComponent();
		return Listener;
	};
	auto* Ear = AddEar(Wall);

	auto* Player = World->SpawnActor<AUWInvestigatorCharacter>(PlayerClass,FVector(0,0,92),FRotator::ZeroRotator);
	auto* PC = World->SpawnActor<AUWPlayerController>(ControllerClass);
	if (!Player || !PC || !Player->InvestigatorDefinition || !Player->InteractionComponent)
	{
		AddError(TEXT("Investigator needs the real controller, definition and interaction component"));
		return false;
	}
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	PC->SetControlRotation(FRotator::ZeroRotator);
	auto* ASC = Player->GetAbilitySystemComponent();
	UUWInteractionComponent* Carry = Player->InteractionComponent;
	auto* Camera = Player->FindComponentByClass<UCameraComponent>();
	auto* View = Player->GetFirstPersonMesh();
	if (!ASC || !Camera || !View)
	{
		AddError(TEXT("Missing ASC, camera or first person mesh"));
		return false;
	}
	View->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	FAssetCompilingManager::Get().FinishAllCompilation();

	auto* Body = Cast<UUWInvestigatorAnimInstance>(Player->GetMesh()->GetAnimInstance());
	auto* ViewAnim = Cast<UUWInvestigatorViewAnimInstance>(View->GetAnimInstance());
	if (!TestNotNull(TEXT("Full-body animation instance"), Body)
		|| !TestNotNull(TEXT("First-person animation instance"), ViewAnim)) return false;
	// 临时世界在同一编辑器帧内完成模拟，须先等姿势搜索索引就绪。
	const UChooserTable* Chooser = Body->MotionChooser.LoadSynchronous();
	if (!TestNotNull(TEXT("Motion chooser"), Chooser)) return false;
	for (const auto& Group : UW::Animation::Groups)
	{
		TArray<TObjectPtr<UPoseSearchDatabase>> Selection;
		if (!Group.Query().Choose(Chooser, Selection) || Selection.IsEmpty()
			|| UE::PoseSearch::FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex(Selection[0],
				UE::PoseSearch::ERequestAsyncBuildFlag::NewRequest | UE::PoseSearch::ERequestAsyncBuildFlag::WaitForCompletion)
				!= UE::PoseSearch::EAsyncBuildIndexResult::Success)
		{
			AddError(FString(TEXT("Missing carry locomotion database ")) + Group.Name);
			return false;
		}
	}

	auto* Handle = Player->FindComponentByClass<UPhysicsHandleComponent>();
	if (!TestNotNull(TEXT("Physics handle for large props"), Handle)) return false;
	// 分开读取物品和调查员的听觉事件，确保撞击不会透露投掷者。
	TWeakObjectPtr<AUWPhysicsInteractable> SoundItem;
	int32 Misattributed = 0;
	const auto HearingID = UAISense::GetSenseID<UAISense_Hearing>();
	TArray<FVector> ImpactPoints;
	auto Step = [&](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Test.TickTestWorld(1.f / 60.f);
			for (AActor* Source : {static_cast<AActor*>(Player), static_cast<AActor*>(SoundItem.Get())})
			{
				if (!Source) continue;
				const auto* Info = Ear->GetActorInfo(*Source);
				if (!Info || !Info->LastSensedStimuli.IsValidIndex(HearingID)) continue;
				const auto& Event = Info->LastSensedStimuli[HearingID];
				if (Event.Tag == UWGameplayTags::Noise::Interaction::Impact.GetTag().GetTagName())
				{
					if (Source == Player) ++Misattributed;
					else ImpactPoints.Add(Event.StimulusLocation);
				}
				Ear->ForgetActor(Source);
			}
		}
	};
	// 用控制器转交给角色的同一入口模拟一次按下及松开。
	auto Tap = [Player](FGameplayTag InputTag)
	{
		Player->SetAbilityInput(InputTag,true);
		Player->SetAbilityInput(InputTag,false);
	};
	// 测试从地面拾取和水平拿取两种姿势。
	auto PickUp = [&](const TCHAR* Name, bool bGround = false) -> AUWPhysicsInteractable*
	{
		const FString Path = FString::Printf(TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_%s.BP_%s_C"),Name,Name);
		auto* Class = LoadClass<AUWPhysicsInteractable>(nullptr,*Path);
		if (!TestNotNull(Path,Class)) return nullptr;
		FAssetCompilingManager::Get().FinishAllCompilation();
		const FVector At = bGround ? FVector(95,0,8) : Camera->GetComponentLocation() + PC->GetControlRotation().Vector() * 115.f;
		auto* Item = World->SpawnActor<AUWPhysicsInteractable>(Class,At,FRotator::ZeroRotator);
		if (!Item || !Item->Mesh || !Item->Definition)
		{
			AddError(Path + TEXT(" lacks a mesh or definition"));
			return nullptr;
		}
		if (bGround)
		{
			Step(35);
			PC->SetControlRotation((Item->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
		}
		Tap(Input::Interact);
		Step(18);
		if (bGround)
		{
			TestTrue(TEXT("A stone on the floor lifts clear of the ground"), Carry->GetHeldItem() == Item && Item->GetActorLocation().Z > 50.);
			PC->SetControlRotation(FRotator::ZeroRotator);
			Step(35);
		}
		if (!TestTrue(Path + TEXT(" persists after releasing the interact button"),
			Carry->GetHeldItem() == Item && ASC->HasMatchingGameplayTag(State::Holding))) return nullptr;
		SoundItem = Item;
		return Item;
	};
	// 两套动画实例都须使用指定的手腕 IK 权重。
	auto CheckHands = [&](bool bRight, bool bLeft)
	{
		for (const auto* Mesh : {Player->GetMesh(),View})
		{
			const auto* Anim = Cast<UUWInvestigatorGripAnimInstance>(Mesh->GetAnimInstance());
			TestTrue(Mesh->GetName() + TEXT(" hand IK weights"),Anim
				&& FMath::IsNearlyEqual(Anim->CarryRightAlpha,bRight ? 1.f : 0.f,.02f)
				&& FMath::IsNearlyEqual(Anim->CarryLeftAlpha,bLeft ? 1.f : 0.f,.02f));
			if (Anim && bRight)
			{
				const double RightError = FVector::Dist(Mesh->GetSocketLocation(TEXT("hand_r")), Anim->CarryRightTarget);
				const double LeftError = bLeft ? FVector::Dist(Mesh->GetSocketLocation(TEXT("hand_l")), Anim->CarryLeftTarget) : 0.;
				TestTrue(Mesh->GetName() + TEXT(" default wrist positions reach their targets"), RightError < 1. && LeftError < 1.);
				AddInfo(FString::Printf(TEXT("Grip %s R %.1f L %.1f cm"), *Mesh->GetName(), RightError, LeftError));
			}
		}
	};

	// 检查真实骨骼挂载、手腕握点和手柄互斥，避免只验证持物标签。
	auto IsInHand = [&](const AUWPhysicsInteractable* Item)
	{
		const auto* Mesh = Item->Mesh.Get();
		const FVector Grip = Item->GetActorTransform().TransformPositionNoScale(Item->Definition->RightGrip);
		return Carry->GetHeldItem() == Item && Item->Definition->CarryMode == EUWCarryMode::AttachToHand
			&& Mesh->GetAttachParent() == View && Mesh->GetAttachSocketName() == TEXT("hand_r")
			&& Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Mesh->IsSimulatingPhysics()
			&& Mesh->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson
			&& !Handle->GetGrabbedComponent() && !Handle->IsComponentTickEnabled()
			&& Grip.Equals(View->GetSocketLocation(TEXT("hand_r")), .1);
	};
	// 检查物理大件仍由手柄持续驱动。
	auto UsesHandle = [&](const AUWPhysicsInteractable* Item)
	{
		return Item->Definition->CarryMode == EUWCarryMode::PhysicsHandle && !Item->Mesh->GetAttachParent()
			&& Body->CarryAnimationAlpha == 0.f && ViewAnim->HeldArmAlpha == 0.f && !Body->CarryAnimation
			&& Item->Mesh->IsSimulatingPhysics() && Handle->GetGrabbedComponent() == Item->Mesh
			&& Handle->IsComponentTickEnabled();
	};
	// 放下、投掷和取消都要回到世界渲染与可碰撞的刚体状态。
	auto Released = [&](const AUWPhysicsInteractable* Item)
	{
		return !Carry->GetHeldItem() && !Item->Mesh->GetAttachParent() && Item->Mesh->IsSimulatingPhysics()
			&& Item->Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
			&& Item->Mesh->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::None
			&& !ASC->HasMatchingGameplayTag(State::Holding);
	};

	Step(15);
	// 交互检测需要在按键当帧确认遮挡，长按提前松开只取消一次。
	const FVector Eye = Camera->GetComponentLocation();
	auto* Switch = World->SpawnActor<AUWInteractionTestTarget>(Eye + FVector(140,0,0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Interaction fixture"), Switch)) return false;
	auto* Screen = Block(Eye + FVector(65,0,0),FVector(3,80,80));
	Tap(Input::Interact);
	TestEqual(TEXT("Cannot use a switch through a wall"), Switch->Starts, 0);
	Screen->Destroy();
	TestFalse(TEXT("A target with no secondary action ignores it"), Carry->SecondaryInteraction());
	Switch->bOfferSecondary = true;
	TestTrue(TEXT("A switch can receive secondary input without a primary interaction"),
		Carry->SecondaryInteraction() && Switch->SecondaryCount == 1 && Switch->Starts == 0 && Switch->Completed == 0);
	Tap(Input::Interact);
	TestTrue(TEXT("Tap completes once"), Switch->Starts == 1 && Switch->Completed == 1);
	Switch->Duration = .35f;
	Player->SetAbilityInput(Input::Interact, true);
	TestFalse(TEXT("A primary hold prevents a secondary action"), Carry->SecondaryInteraction());
	Step(8);
	Player->SetAbilityInput(Input::Interact, false);
	TestTrue(TEXT("Short hold cancels without completing"), Switch->Cancelled == 1 && Switch->Completed == 1
		&& Switch->Progress > 0.f && Switch->Progress < 1.f);
	Player->SetAbilityInput(Input::Interact, true);
	Step(32);
	Player->SetAbilityInput(Input::Interact, false);
	TestTrue(TEXT("Full hold finishes once"), Switch->Completed == 2 && Switch->Cancelled == 1 && Switch->Progress == 1.f);
	Player->SetAbilityInput(Input::Interact, true);
	Step(5);
	PC->SetControlRotation(FRotator(0,80,0));
	Step(3);
	Player->SetAbilityInput(Input::Interact, false);
	TestTrue(TEXT("Looking away cancels the hold once"), Switch->Completed == 2 && Switch->Cancelled == 2);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Switch->Destroy();
	auto* Stone = PickUp(TEXT("Stone"), true);
	if (!Stone) return false;
	// 持物期间重复按主键不能丢弃手中物品，也不能拿走准心下的第二件。
	auto* Second = World->SpawnActor<AUWPhysicsInteractable>(Stone->GetClass(),
		Camera->GetComponentLocation() + PC->GetControlRotation().Vector() * 125.f, FRotator::ZeroRotator);
	if (!Second) return false;
	Tap(Input::Interact);
	TestTrue(TEXT("Primary input keeps first item and rejects a second pickup"),
		Carry->GetHeldItem() == Stone && IsInHand(Stone) && Second->Mesh->IsSimulatingPhysics()
		&& IUWInteractable::Execute_QueryInteraction(Second, Player).Prompt.IsEmpty());
	Second->Destroy();
	// 检查实际骨骼、运动匹配结果和镜头内位置。
	auto CheckStonePose = [&](const TCHAR* Stage)
	{
		CheckHands(false,false);
		TestTrue(TEXT("The stone stays attached while GASP drives locomotion"),
			IsInHand(Stone) && Body->bMatchingActive && Body->MatchedPose.SelectedAnim);
		TestTrue(TEXT("The hand layer uses the stone sequence at full weight"),
			Body->CarryAnimation && Body->CarryAnimation == Stone->Definition->HoldAnimation
			&& FMath::IsNearlyEqual(Body->CarryAnimationAlpha, 1.f)
			&& FMath::IsNearlyEqual(ViewAnim->HeldArmAlpha, ViewAnim->HoldStability));
		const FVector D = PC->GetControlRotation().UnrotateVector(Stone->GetActorLocation() - Camera->GetComponentLocation());
		const double HalfWidth = D.X * FMath::Tan(FMath::DegreesToRadians(Camera->FirstPersonFieldOfView * .5));
		AddInfo(FString::Printf(TEXT("Stone pose %s camera %s sample %.3f"), Stage, *D.ToString(), Body->CarryAnimationTime));
		TestTrue(FString(Stage) + TEXT(" stone center in view"), D.X > 0. && FMath::Abs(D.Y) < HalfWidth
			&& FMath::Abs(D.Z) < HalfWidth / Camera->AspectRatio);
		for (const auto* Mesh : {Player->GetMesh(), View})
		{
			const FQuat Finger = Mesh->GetSocketTransform(TEXT("middle_02_r"), RTS_ParentBoneSpace).GetRotation();
			TestTrue(Mesh->GetName() + TEXT(" middle finger curls around the stone"),
				Finger.AngularDistance(FQuat::Identity) > FMath::DegreesToRadians(22.));
		}
	};
	CheckStonePose(TEXT("standing"));
	Carry->AdjustDistance(-4.f);
	Step(24);
	CheckStonePose(TEXT("near"));
	Carry->AdjustDistance(7.f);
	Step(24);
	CheckStonePose(TEXT("far"));
	Carry->AdjustDistance(-3.5f);
	Step(24);
	CheckStonePose(TEXT("centered"));
	TestTrue(TEXT("The stone attaches to the first-person hand with no active handle"), IsInHand(Stone));
	const FVector Before = Stone->GetActorLocation();
	const FTransform GripPose = Stone->Mesh->GetRelativeTransform();
	AddInfo(FString::Printf(TEXT("Held stone: hand-local %s, grip error %.3f cm"),
		*GripPose.GetLocation().ToString(), FVector::Dist(Stone->GetActorTransform().TransformPositionNoScale(Stone->Definition->RightGrip),
			View->GetSocketLocation(TEXT("hand_r")))));
	const float DefaultTime = Body->CarryAnimationTime;
	Carry->AdjustDistance(1.f);
	Step(18);
	CheckStonePose(TEXT("extended"));
	TestTrue(TEXT("Scroll advances the authored arm pose"), Body->CarryAnimationTime > DefaultTime);
	TestTrue(TEXT("Scroll moves the hand and the stone together"),
		IsInHand(Stone) && FVector::Dist(Before, Stone->GetActorLocation()) > 1.f);
	// 转身低头再回正，持物姿势应随视角转动，手部挂点不能漂移。
	PC->SetControlRotation(FRotator(-28, 65, 0));
	Player->FaceRotation(PC->GetControlRotation(), 1.f / 60.f);
	Step(32);
	CheckStonePose(TEXT("looking down"));
	TestTrue(TEXT("Hand attachment stays fixed while turning and looking down"),
		IsInHand(Stone) && Stone->Mesh->GetRelativeTransform().Equals(GripPose, .01)
		&& FVector::Dist(Before, Stone->GetActorLocation()) > 15.);
	Carry->AdjustDistance(-1.f);
	PC->SetControlRotation(FRotator(30, 0, 0));
	Player->FaceRotation(PC->GetControlRotation(), 1.f / 60.f);
	Step(30);
	CheckStonePose(TEXT("looking up"));
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(40);
	TestTrue(TEXT("Hand returns to its original grip without feedback drift"), IsInHand(Stone)
		&& Stone->Mesh->GetRelativeTransform().Equals(GripPose, .01) && FVector::Dist(Before, Stone->GetActorLocation()) < 5.);
	// 记录蹲下与起身期间每一帧相对镜头的最大位移，检查姿势切换有无跳变。
	auto ChangeStance = [&](bool bCrouch)
	{
		FVector Previous = Stone->GetActorLocation() - Camera->GetComponentLocation();
		double MaxStep = 0.;
		Player->SetAbilityInput(Input::Crouch, bCrouch);
		for (int32 I = 0; I < 26; ++I)
		{
			Step(1);
			const FVector Current = Stone->GetActorLocation() - Camera->GetComponentLocation();
			MaxStep = FMath::Max(MaxStep, FVector::Dist(Previous, Current));
			Previous = Current;
		}
		AddInfo(FString::Printf(TEXT("Hold transition crouch=%d max step %.2f cm"), bCrouch, MaxStep));
		TestTrue(TEXT("Changing stance keeps the stone attached without a sudden jump"), IsInHand(Stone) && MaxStep < 10.);
	};
	ChangeStance(true);
	CheckStonePose(TEXT("crouched"));
	TestTrue(TEXT("Crouching lowers the attached stone with the hand"),
		Player->bIsCrouched && IsInHand(Stone) && Stone->GetActorLocation().Z < Before.Z - 10.);
	ChangeStance(false);
	TestTrue(TEXT("Standing again keeps the hand attachment"), !Player->bIsCrouched && IsInHand(Stone));
	Carry->SecondaryInteraction();
	TestTrue(TEXT("Secondary input detaches the stone and restores simulation"), Released(Stone));
	Stone->Destroy();
	Step(18);
	CheckHands(false,false);
	TestTrue(TEXT("Dropping the stone clears the arm layer"),
		!Body->CarryAnimation && Body->CarryAnimationAlpha == 0.f && ViewAnim->HeldArmAlpha == 0.f);

	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	ImpactPoints.Reset();
	const double StartX = Stone->Mesh->GetComponentLocation().X;
	Tap(Input::Throw);
	Step(3);
	TestTrue(TEXT("Throw detaches the stone and moves the rigid body forward"),
		Released(Stone) && Stone->Mesh->GetComponentLocation().X > StartX + 5.);
	Step(120);
	// 同一次投掷先撞墙再落地，听觉应随撞击点更新，不能算到投掷者身上。
	for (const FVector& Point : ImpactPoints) AddInfo(FString::Printf(TEXT("Heard stone hit at %s"), *Point.ToString()));
	TestTrue(TEXT("One throw reports both wall and floor impacts from the stone"),
		ImpactPoints.Num() >= 2 && Misattributed == 0 && FMath::Abs(ImpactPoints[0].X - 330.) < 25.
		&& ImpactPoints[0].Z > 40. && FMath::Abs(ImpactPoints.Last().Z) < 10.);
	Stone->Destroy();

	// 自然高抛保留出手瞬间的手腕朝向，检查真实起点和落地广播。
	PC->SetControlRotation(FRotator(70, 90, 0));
	Step(5);
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	ImpactPoints.Reset();
	const FTransform InHand = Stone->GetActorTransform();
	Tap(Input::Throw);
	TestTrue(TEXT("High throw starts at the visible hand pose"), Released(Stone)
		&& Stone->GetActorTransform().Equals(InHand, .1));
	Step(300);
	TestTrue(TEXT("A natural high throw is heard on landing"),
		!ImpactPoints.IsEmpty() && FMath::Abs(ImpactPoints[0].Z) < 10.);
	Stone->Destroy();

	// 不规则石块的回弹受手腕朝向影响。仅在多次撞击用例中固定初始朝向，保留原有冲量和声音阈值。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	ImpactPoints.Reset();
	Tap(Input::Throw);
	Stone->SetActorRotation(FRotator(0, 90, 0), ETeleportType::TeleportPhysics);
	Step(300);
	for (const FVector& Point : ImpactPoints) AddInfo(FString::Printf(TEXT("High throw ground impact at %s"), *Point.ToString()));
	TestTrue(TEXT("Repeated ground impacts from one high throw are audible"),
		ImpactPoints.Num() >= 2 && FMath::Abs(ImpactPoints[0].Z) < 10. && FMath::Abs(ImpactPoints[1].Z) < 10.);
	const int32 HeardAtRest = ImpactPoints.Num();
	Step(60);
	TestTrue(TEXT("A resting stone emits no additional noise"),
		!Stone->Mesh->IsSimulatingPhysics() && ImpactPoints.Num() == HeardAtRest);
	Stone->Destroy();
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(5);

	// 在飞行途中以倾斜的重物斜向上撞击石头，检查实际碰撞后的速度和广播。
	TestFalse(TEXT("The investigator does not add a character push force"), Player->GetCharacterMovement()->bEnablePhysicsInteraction);
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	ImpactPoints.Reset();
	Tap(Input::Throw);
	Step(4);
	const FVector FreeFlight = Stone->Mesh->GetPhysicsLinearVelocity();
	auto* Striker = World->SpawnActor<AActor>();
	auto* Plate = NewObject<UBoxComponent>(Striker);
	Striker->SetRootComponent(Plate);
	Plate->InitBoxExtent(FVector(95, 90, 12));
	Plate->SetCollisionProfileName(TEXT("PhysicsActor"));
	Plate->SetWorldLocationAndRotation(Stone->GetActorLocation() + FVector(78, 0, -78), FRotator(45, 0, 0));
	Plate->RegisterComponent();
	Plate->SetSimulatePhysics(true);
	Plate->SetMassOverrideInKg(NAME_None, 20.f);
	Plate->SetEnableGravity(false);
	Plate->SetPhysicsLinearVelocity(FVector(-510, 0, 510));
	for (int32 Frame = 0; Frame < 9 && Stone->Mesh->GetPhysicsLinearVelocity().X > FreeFlight.X * .7; ++Frame) Step(1);
	const FVector Rebound = Stone->Mesh->GetPhysicsLinearVelocity();
	const double Spin = Stone->Mesh->GetPhysicsAngularVelocityInDegrees().Size();
	Striker->Destroy();
	Step(6);
	AddInfo(FString::Printf(TEXT("Dynamic hit: launch %.1f, rebound horizontal %.1f, vertical %.1f cm/s, spin %.1f deg/s"),
		FreeFlight.X, Rebound.Size2D(), Rebound.Z, Spin));
	TestTrue(TEXT("A moving heavy object cannot launch a thrown stone"),
		FreeFlight.X > 600. && Rebound.Size2D() <= Stone->Definition->MaxDeflectedSpeed + 1.
		&& Rebound.Z <= Stone->Definition->MaxDeflectedRiseSpeed + 1. && Spin <= Stone->Definition->MaxDeflectedSpin + 1.);
	TestTrue(TEXT("The dynamic hit still makes a sound at the airborne collision point"),
		!ImpactPoints.IsEmpty() && ImpactPoints[0].Z > 40.);
	Step(240);
	TestFalse(TEXT("Deflected stone still locks after landing"), Stone->Mesh->IsSimulatingPhysics());
	Stone->Destroy();

	// 在真实持物位置下方搭建临时桌面，测试不使用物体原点到地面的高度。
	auto ShelfBelow = [&](const AUWPhysicsInteractable* Prop, double Clearance)
	{
		// 木椅的根网格只有坐垫，支撑面必须放在复合碰撞体的椅腿下方。
		const FBox Bounds = Prop->Mesh->GetBodySetup()->AggGeom.CalcAABB(Prop->GetActorTransform());
		auto* Shelf = Block(Bounds.GetCenter() - FVector(0, 0, Bounds.GetExtent().Z + Clearance + 2.), FVector(50, 50, 2));
		CastChecked<UBoxComponent>(Shelf->GetRootComponent())->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		return Shelf;
	};
	auto* FarWall = Block(FVector(1370,0,110), FVector(2,2,2));
	auto* FarEar = AddEar(FarWall);
	// 中落差只传到近处，超过满响高度时远处也能听见同一件物品。
	for (bool bHigh : {false, true})
	{
		Stone = PickUp(TEXT("Stone"));
		if (!Stone) return false;
		AActor* Shelf = bHigh ? nullptr : ShelfBelow(Stone, 40.);
		ImpactPoints.Reset();
		Carry->SecondaryInteraction();
		TestTrue(TEXT("A regular drop releases immediately"), Released(Stone));
		for (int32 I = 0; I < 50 && ImpactPoints.IsEmpty(); ++I) Step(1);
		Step(2);
		TestTrue(TEXT("The nearby listener hears the first impact at the support"), !ImpactPoints.IsEmpty()
			&& FMath::Abs(ImpactPoints[0].Z - (Shelf ? Shelf->GetActorLocation().Z + 2. : 0.)) < 5.);
		TestEqual(TEXT("Only the high drop reaches the distant listener"), FarEar->GetActorInfo(*Stone) != nullptr, bHigh);
		Stone->Destroy();
		if (Shelf) Shelf->Destroy();
		Step(8);
	}
	FarWall->Destroy();

	// 轻放期间仍处于持有状态，不允许重复按键或投掷改变已经选定的动作。
	for (const TCHAR* Name : {TEXT("Stone"), TEXT("Chair"), TEXT("Mirror")})
	{
		auto* Prop = PickUp(Name);
		if (!Prop) return false;
		auto* Shelf = ShelfBelow(Prop, 8.);
		Step(3);
		ImpactPoints.Reset();
		const double InitialZ = Prop->GetActorLocation().Z;
		Carry->SecondaryInteraction();
		Step(6);
		const double MidZ = Prop->GetActorLocation().Z;
		TestTrue(FString(Name) + TEXT(" is lowered smoothly before release"), Carry->GetHeldItem() == Prop
			&& MidZ < InitialZ - 1. && ASC->HasMatchingGameplayTag(State::Holding));
		Carry->SecondaryInteraction();
		Tap(Input::Throw);
		TestTrue(TEXT("Extra input cannot turn placement into a throw"), Carry->GetHeldItem() == Prop);
		Step(10);
		AddInfo(FString::Printf(TEXT("Place %s: start %.1f, middle %.1f, release %.1f, events %d"), Name,
			InitialZ, MidZ, Prop->GetActorLocation().Z, ImpactPoints.Num()));
		TestTrue(FString(Name) + TEXT(" resumes physics without an AI impact or a stale grip"), Released(Prop)
			&& Prop->GetActorLocation().Z < MidZ && !Handle->GetGrabbedComponent() && ImpactPoints.IsEmpty());
		// 首次接触后立即失去支撑，下一次落地必须能重新吸引怪异。
		Shelf->Destroy();
		Step(55);
		TestTrue(FString(Name) + TEXT(" can be heard falling off the shelf after gentle contact"),
			!ImpactPoints.IsEmpty() && ImpactPoints[0].Z < 10.);
		Prop->Destroy();
		Step(8);
	}

	// 右手挂载的石头可在蹲姿低头时放到地上，动作开始后允许抬头。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	Player->SetAbilityInput(Input::Crouch, true);
	PC->SetControlRotation(FRotator(-65,0,0));
	Step(32);
	ImpactPoints.Reset();
	const double CrouchZ = Stone->GetActorLocation().Z;
	Carry->SecondaryInteraction();
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(6);
	TestTrue(TEXT("Crouching and looking down reaches the floor"), Carry->GetHeldItem() == Stone
		&& Stone->GetActorLocation().Z < CrouchZ - 2.);
	Step(40);
	AddInfo(FString::Printf(TEXT("Crouch place: start %.1f, rest %.1f, events %d"), CrouchZ, Stone->GetActorLocation().Z, ImpactPoints.Num()));
	TestTrue(TEXT("Quiet ground placement settles without attracting the listener"),
		!Carry->GetHeldItem() && Stone->GetActorLocation().Z < 10. && ImpactPoints.IsEmpty());
	Stone->Destroy();
	Player->SetAbilityInput(Input::Crouch, false);
	Step(32);

	// 实际蹲伏搬运时，物理手柄可能已经把椅腿或镜框压在地面。
	for (const TCHAR* Name : {TEXT("Chair"), TEXT("Mirror")})
	{
		auto* Prop = PickUp(Name);
		if (!Prop) return false;
		Player->SetAbilityInput(Input::Crouch, true);
		PC->SetControlRotation(FRotator(-60,0,0));
		// 镜框比椅腿短，沿用滚轮将镜子往前下方送到轻放高度。
		if (FCString::Strcmp(Name, TEXT("Mirror")) == 0) Carry->AdjustDistance(4.f);
		Step(48);
		ImpactPoints.Reset();
		const FVector Initial = Prop->GetActorLocation();
		Carry->SecondaryInteraction();
		Step(5);
		TestTrue(FString(Name) + TEXT(" supports crouched placement on a flat floor"), Carry->GetHeldItem() == Prop);
		Step(15);
		AddInfo(FString::Printf(TEXT("Crouch %s: start %s, end %s, events %d"), Name, *Initial.ToString(),
			*Prop->GetActorLocation().ToString(), ImpactPoints.Num()));
		TestTrue(FString(Name) + TEXT(" ground placement completes quietly"),
			!Carry->GetHeldItem() && !ASC->HasMatchingGameplayTag(State::HoldingHeavy) && ImpactPoints.IsEmpty());
		Prop->Destroy();
		Player->SetAbilityInput(Input::Crouch, false);
		PC->SetControlRotation(FRotator::ZeroRotator);
		Step(32);
	}

	// 出现轻放提示时仍能直接投掷，侧向移动的手腕不能给投掷附加速度。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	for (int32 Frame = 0; Frame < 12; ++Frame)
	{
		Player->AddMovementInput(FVector::RightVector);
		Step(1);
	}
	auto* ThrowShelf = ShelfBelow(Stone, 8.);
	Step(1);
	Tap(Input::Throw);
	// Chaos 在下一次物理步才消耗投掷冲量。
	Step(1);
	const FVector Launch = Stone->Mesh->GetPhysicsLinearVelocity();
	AddInfo(FString::Printf(TEXT("Release from a moving hand: %s, mass %.3f, impulse %.1f"), *Launch.ToString(), Stone->Mesh->GetMass(), Stone->Definition->ThrowImpulse));
	TestTrue(TEXT("Throwing instead of placing keeps the configured impulse and direction"),
		Released(Stone) && FMath::Abs(Launch.Y) < 1. && FMath::Abs(Launch.Z - World->GetGravityZ() / 60.) < 1.
		&& FMath::IsNearlyEqual(Launch.X * Stone->Mesh->GetMass(), double(Stone->Definition->ThrowImpulse), .01 * Stone->Definition->ThrowImpulse));
	ThrowShelf->Destroy();
	Stone->Destroy();
	Player->GetCharacterMovement()->StopMovementImmediately();
	Player->SetActorLocation(FVector(0,0,92), false, nullptr, ETeleportType::TeleportPhysics);
	Step(15);

	// 已选落点在下放期间消失时，让物体自然掉落，不能悬浮或继续静音。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	auto* LostShelf = ShelfBelow(Stone, 7.);
	ImpactPoints.Reset();
	Carry->SecondaryInteraction();
	Step(5);
	TestTrue(TEXT("The stone starts a controlled placement"), Carry->GetHeldItem() == Stone);
	LostShelf->Destroy();
	Step(2);
	TestTrue(TEXT("Losing support restores ordinary physics"), Released(Stone));
	Step(55);
	TestTrue(TEXT("The subsequent fall to the floor is audible"), !ImpactPoints.IsEmpty() && ImpactPoints[0].Z < 10.);
	Stone->Destroy();
	Step(10);

	// 站立看向远处地面小物件，稍偏离中心也应可以拾取，超距时仍不可用。
	auto* StoneClass = LoadClass<AUWPhysicsInteractable>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Stone.BP_Stone_C"));
	auto* GroundStone = World->SpawnActor<AUWPhysicsInteractable>(StoneClass,FVector(255,0,7),FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Stone on the street"), GroundStone)) return false;
	Step(90);
	TestFalse(TEXT("A stone placed in the level settles before its first pickup"), GroundStone->Mesh->IsSimulatingPhysics());
	PC->SetControlRotation((GroundStone->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
	Tap(Input::Interact);
	TestNull(TEXT("Standing pickup respects horizontal reach"), Carry->GetHeldItem());
	GroundStone->SetActorLocation(FVector(207,0,6),false,nullptr,ETeleportType::TeleportPhysics);
	Step(24);
	const FVector ToStone = GroundStone->GetActorLocation() - Camera->GetComponentLocation();
	PC->SetControlRotation((ToStone + FVector(0,11,0)).Rotation());
	Tap(Input::Interact);
	TestTrue(TEXT("Standing can pick a small visible object at 207 cm with a slight aim offset"),
		!Player->bIsCrouched && Carry->GetHeldItem() == GroundStone);
	if (Carry->GetHeldItem()) Carry->SecondaryInteraction();
	// 挂载会立即移动物品，重新摆回远处再独立验证精准拾取。
	GroundStone->SetActorLocation(FVector(207,0,6), false, nullptr, ETeleportType::TeleportPhysics);
	Step(45);
	PC->SetControlRotation((GroundStone->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
	Tap(Input::Interact);
	TestTrue(TEXT("Direct standing pickup uses ground reach, independent of eye height"), Carry->GetHeldItem() == GroundStone);
	Step(40);
	TestTrue(TEXT("The distant pickup reaches the hand without being dropped"),
		Carry->GetHeldItem() == GroundStone && GroundStone->GetActorLocation().Z > 50.);
	if (Carry->GetHeldItem()) Carry->SecondaryInteraction();
	GroundStone->Destroy();
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(15);

	// 贴近薄墙投掷，必须从玩家一侧起飞。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	const double WallX = (Camera->GetComponentLocation().X + Stone->GetActorLocation().X) * .5;
	auto* CloseWall = Block(FVector(WallX, 0, 140), FVector(1, 100, 110));
	Tap(Input::Throw);
	TestTrue(TEXT("A wall between eye and hand moves the throw origin to the near side"),
		Released(Stone) && Stone->GetActorLocation().X < WallX - 1.);
	Step(8);
	TestTrue(TEXT("An attached item cannot be thrown through a thin wall"), Stone->GetActorLocation().X < WallX);
	CloseWall->Destroy();
	Stone->Destroy();
	Step(12);

	// 中断交互应解除挂载并自然落下，销毁持有物也不得残留状态。
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	const FGameplayTagContainer CarryTags(UWGameplayTags::Ability::Investigator::Carry.GetTag());
	ASC->CancelAbilities(&CarryTags);
	TestTrue(TEXT("Cancelled hand carry drops without throw impulse"), Released(Stone)
		&& Stone->Mesh->GetPhysicsLinearVelocity().Size2D() < 150.);
	Stone->Destroy();
	Step(12);
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	Stone->Destroy();
	Step(12);
	TestTrue(TEXT("Destroying an attached stone clears holding state"),
		!Carry->GetHeldItem() && !ASC->HasMatchingGameplayTag(State::Interacting) && !ASC->HasMatchingGameplayTag(State::Holding));

	const float FreeSpeed = Player->GetCharacterMovement()->MaxWalkSpeed;
	auto* Chair = PickUp(TEXT("Chair"));
	if (!Chair) return false;
	CheckHands(true,true);
	TestTrue(TEXT("Chair stays on the physical handle"), UsesHandle(Chair));
	const FVector ChairBefore = Chair->GetActorLocation();
	Carry->AdjustDistance(1.f);
	Step(18);
	TestTrue(TEXT("Scroll moves the physical chair"), UsesHandle(Chair) && FVector::Dist(ChairBefore, Chair->GetActorLocation()) > 1.);
	Player->SetAbilityInput(Input::Sprint,true);
	TestTrue(TEXT("Carrying the chair blocks sprint intent"),
		ASC->HasMatchingGameplayTag(State::HoldingHeavy) && ASC->HasMatchingGameplayTag(State::BlockSprint)
		&& !Player->HasSprintIntent() && FMath::IsNearlyEqual(Player->GetCharacterMovement()->MaxWalkSpeed, FreeSpeed * Chair->Definition->MoveSpeedMultiplier));
	Player->SetAbilityInput(Input::Sprint,false);
	Player->SetActorLocation(FVector(-800,0,92),false,nullptr,ETeleportType::TeleportPhysics);
	Step(12);
	TestTrue(TEXT("Moving beyond reach releases the chair and all carry restrictions"),
		!Carry->GetHeldItem() && Chair->Mesh->IsSimulatingPhysics() && !ASC->HasMatchingGameplayTag(State::Holding)
		&& !ASC->HasMatchingGameplayTag(State::HoldingHeavy) && !ASC->HasMatchingGameplayTag(State::BlockSprint)
		&& FMath::IsNearlyEqual(Player->GetCharacterMovement()->MaxWalkSpeed, FreeSpeed));
	Chair->Destroy();
	auto* Mirror = PickUp(TEXT("Mirror"));
	if (!Mirror) return false;
	CheckHands(true,true);
	TestTrue(TEXT("Mirror stays on the physical handle"), UsesHandle(Mirror));
	PC->UnPossess();
	Step(2);
	TestTrue(TEXT("Unpossessing the investigator releases rather than throws the mirror"),
		!Carry->GetHeldItem() && !ASC->HasMatchingGameplayTag(State::Holding)
		&& Mirror->Mesh->IsSimulatingPhysics() && Mirror->Mesh->GetPhysicsLinearVelocity().Size2D() < 150.);
	Mirror->Destroy();
	PC->Possess(Player);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(8);
	// 空旷平地投掷，检查飞行有足够距离、落地后停止翻滚，确认角色走过时不会踢动它。
	PC->SetControlRotation(FRotator(0,90,0));
	Step(4);
	Stone = PickUp(TEXT("Stone"));
	if (!Stone) return false;
	Tap(Input::Throw);
	Step(35);
	const double Flight = Stone->GetActorLocation().Y;
	Step(85);
	const FVector AtTwoSeconds = Stone->GetActorLocation();
	Step(120);
	const FVector Rest = Stone->GetActorLocation();
	Step(60);
	const double Drift = FVector::Dist(Stone->GetActorLocation(), Rest);
	AddInfo(FString::Printf(TEXT("Stone: angular damping %.1f, Y at 0.58/2/4 s %.1f / %.1f / %.1f cm, drift in 1 s %.2f cm"),
		Stone->Mesh->GetAngularDamping(), Flight, AtTwoSeconds.Y, Rest.Y, Drift));
	TestTrue(TEXT("A full throw flies freely and settles near the landing point on level ground"),
		Flight > 450. && Rest.Y < Flight + 550. && Drift < 1. && Rest.Z > 0. && Rest.Z < 9.);
	// 调查员走过已停稳的石头，既不应踢动石头，也不应被它绊住。
	const FTransform Settled = Stone->GetActorTransform();
	AddInfo(FString::Printf(TEXT("Stone at rest: sim=%d awake=%d speed=%.3f spin=%.3f Pawn=%d"),
		Stone->Mesh->IsSimulatingPhysics(), Stone->Mesh->IsAnyRigidBodyAwake(), Stone->Mesh->GetPhysicsLinearVelocity().Size(),
		Stone->Mesh->GetPhysicsAngularVelocityInDegrees().Size(), int32(Stone->Mesh->GetCollisionResponseToChannel(ECC_Pawn))));
	TestTrue(TEXT("Settled stone stays solid and ignores pawns"),
		!Stone->Mesh->IsSimulatingPhysics() && Stone->Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
		&& Stone->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore);
	const FVector Home = Player->GetActorLocation();
	Player->SetActorLocation(FVector(Rest.X - 100., Rest.Y, Home.Z),false,nullptr,ETeleportType::TeleportPhysics);
	PC->SetControlRotation(FRotator::ZeroRotator);
	ImpactPoints.Reset();
	for (int32 Frame = 0; Frame < 140 && Player->GetActorLocation().X < Rest.X + 80.; ++Frame)
	{
		Player->AddMovementInput(FVector::ForwardVector);
		Step(1);
	}
	Step(20);
	AddInfo(FString::Printf(TEXT("Walk over stone: player passed by %.1f cm, stone displacement %.3f cm, impacts %d"),
		Player->GetActorLocation().X - Rest.X, FVector::Dist(Stone->GetActorLocation(), Settled.GetLocation()), ImpactPoints.Num()));
	TestTrue(TEXT("The player walks across the stone without moving it or generating an impact"),
		Player->GetActorLocation().X > Rest.X + 65. && Stone->GetActorTransform().Equals(Settled, .01) && ImpactPoints.IsEmpty());
	// 原地回头拿取并再次投掷，检查持物约束和离手后的碰撞是否恢复。
	PC->SetControlRotation((Stone->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
	Tap(Input::Interact);
	Step(24);
	TestTrue(TEXT("Pickup of a settled stone attaches it to the hand again"),
		IsInHand(Stone) && Stone->GetActorLocation().Z > 50.);
	PC->SetControlRotation(FRotator(0,90,0));
	Step(22);
	Player->FaceRotation(PC->GetControlRotation(), 1.f / 60.f);
	// 在匀速行走、冲刺和蹲行时连续采样石头相对镜头的位移。
	for (int32 Stage = 0; Stage < 3; ++Stage)
	{
		if (Stage == 1) Player->SetAbilityInput(Input::Sprint, true);
		if (Stage == 2)
		{
			Player->SetAbilityInput(Input::Sprint, false);
			Player->SetAbilityInput(Input::Crouch, true);
		}
		FBox2D ScreenBounds(ForceInit);
		// 先让步态过渡完成，再采样 90 帧，计算石心在画面宽高上的峰峰值。
		for (int32 I = 0; I < 132; ++I)
		{
			Player->AddMovementInput(FVector::RightVector);
			Step(1);
			if (I < 42) continue;
			const FVector D = PC->GetControlRotation().UnrotateVector(Stone->GetActorLocation() - Camera->GetComponentLocation());
			if (D.X <= 0.)
			{
				AddError(TEXT("The carried stone moved behind the camera"));
				return false;
			}
			const double Width = 2. * D.X * FMath::Tan(FMath::DegreesToRadians(Camera->FirstPersonFieldOfView * .5));
			ScreenBounds += FVector2D(D.Y, Camera->AspectRatio * D.Z) / Width;
		}
		const TCHAR* Gait = Stage == 0 ? TEXT("walking") : Stage == 1 ? TEXT("sprinting") : TEXT("crouch walking");
		CheckStonePose(Gait);
		if (Stage == 1) TestTrue(TEXT("The stone permits sprinting"), ASC->HasMatchingGameplayTag(State::Sprinting));
		if (Stage == 2) TestTrue(TEXT("The stone permits crouch walking"), Player->bIsCrouched && Player->GetVelocity().Size2D() > 1.);
		const FVector2D Swing = ScreenBounds.GetSize() * 100.;
		AddInfo(FString::Printf(TEXT("HoldStability %s: screen span %.2f%% x %.2f%%"), Gait, Swing.X, Swing.Y));
		TestTrue(FString(Gait) + TEXT(" has limited first-person stone sway"), Swing.X < 5. && Swing.Y < 6.);
	}
	Player->SetAbilityInput(Input::Crouch, false);
	Step(45);
	const FVector ThrowStart = Stone->GetActorLocation();
	Tap(Input::Throw);
	Step(12);
	TestTrue(TEXT("Second throw restores physics and pawn collision once clear of the hand"),
		!Carry->GetHeldItem() && Stone->Mesh->IsSimulatingPhysics() && Stone->GetActorLocation().Y > ThrowStart.Y + 80.
		&& Stone->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block);
	Step(288);
	TestFalse(TEXT("Second landing also locks the stone"), Stone->Mesh->IsSimulatingPhysics());
	Stone->Destroy();
	Player->SetActorLocation(Home,false,nullptr,ETeleportType::TeleportPhysics);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(5);

	// 对实际木椅和镜子走近碰撞，再拿起、放下和投掷，验证每次落地都能固定。
	for (const TCHAR* Name : { TEXT("Chair"), TEXT("Mirror") })
	{
		const FString Path = FString::Printf(TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_%s.BP_%s_C"), Name, Name);
		auto* Class = LoadClass<AUWPhysicsInteractable>(nullptr, *Path);
		if (!TestNotNull(Path, Class)) return false;
		const FVector At(Home.X + 145., Home.Y, 52.);
		auto* Prop = World->SpawnActor<AUWPhysicsInteractable>(Class, At, FRotator::ZeroRotator);
		if (!TestNotNull(Path, Prop)) return false;
		SoundItem = Prop;
		TestTrue(Path + TEXT(" ignores feet before the first landing"),
			Prop->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore);
		// 固定后仍要阻挡行走，并允许再次交互。
		auto IsFixed = [Prop]()
		{
			return !Prop->Mesh->IsSimulatingPhysics() && Prop->Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics
				&& Prop->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
				&& Prop->Mesh->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block;
		};
		Step(180);
		TestTrue(Path + TEXT(" settles as an obstacle before first pickup"), IsFixed());
		const FTransform Placed = Prop->GetActorTransform();
		ImpactPoints.Reset();
		for (int32 Frame = 0; Frame < 55; ++Frame)
		{
			Player->AddMovementInput(FVector::ForwardVector);
			Step(1);
		}
		Step(15);
		AddInfo(FString::Printf(TEXT("Walk into %s: player travel %.1f cm, item drift %.3f cm, impacts %d"), Name,
			Player->GetActorLocation().X - Home.X, FVector::Dist(Prop->GetActorLocation(), Placed.GetLocation()), ImpactPoints.Num()));
		TestTrue(Path + TEXT(" stays put when the player walks into it"),
			Player->GetActorLocation().X > Home.X + 40. && Player->GetActorLocation().X < Placed.GetLocation().X
			&& Prop->GetActorTransform().Equals(Placed, .01) && ImpactPoints.IsEmpty());
		Player->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
		Step(5);
		for (bool bThrow : { false, true })
		{
			PC->SetControlRotation((Prop->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
			Tap(Input::Interact);
			Step(20);
			if (!TestTrue(Path + TEXT(" can be picked up after settling"),
				Carry->GetHeldItem() == Prop && Prop->Mesh->IsSimulatingPhysics())) return false;
			PC->SetControlRotation(FRotator::ZeroRotator);
			Step(30);
			const double HeldX = Prop->GetActorLocation().X;
			if (bThrow) Tap(Input::Throw);
			else Carry->SecondaryInteraction();
			Step(12);
			if (bThrow)
			{
				TestTrue(Path + TEXT(" travels freely on throw"),
					Prop->Mesh->IsSimulatingPhysics() && Prop->GetActorLocation().X > HeldX + 30.);
			}
			else
			{
				TestTrue(Path + TEXT(" ignores feet during a normal drop"),
					Prop->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore);
				// 松手后走进落点，重叠时不能把调查员弹开或卡住。
				FVector UnderItem = Prop->GetActorLocation();
				UnderItem.Z = Home.Z;
				Player->SetActorLocation(UnderItem, false, nullptr, ETeleportType::TeleportPhysics);
				Step(240);
				TestTrue(Path + TEXT(" waits for the player to leave before blocking"),
					!Prop->Mesh->IsSimulatingPhysics() && Prop->Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore
					&& FVector::Dist2D(Player->GetActorLocation(), UnderItem) < 1.);
				Player->SetActorLocation(Home - FVector(55,0,0), false, nullptr, ETeleportType::TeleportPhysics);
			}
			Step(bThrow ? 300 : 12);
			TestTrue(Path + (bThrow ? TEXT(" locks after throw") : TEXT(" locks after drop")), IsFixed());
		}
		Prop->Destroy();
		Player->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
		Step(5);
	}

	// 空地起跨失败时继续持物，真正翻越时两种握持方式都要释放。
	for (const TCHAR* Name : {TEXT("Stone"), TEXT("Chair")})
	{
		Player->SetActorLocationAndRotation(FVector(0, 9000, 92), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(FRotator::ZeroRotator);
		Step(20);
		auto* Prop = PickUp(Name);
		if (!Prop) return false;
		Tap(Input::Vault);
		TestTrue(FString(Name) + TEXT(" failed vault preserves carry"), !Player->IsVaulting() && Carry->GetHeldItem() == Prop);
		auto* Obstacle = Block(FVector(90, 9000, 36), FVector(10, 180, 36));
		Tap(Input::Vault);
		TestTrue(FString(Name) + TEXT(" successful vault releases carry"), Player->IsVaulting() && !Carry->GetHeldItem()
			&& !ASC->HasMatchingGameplayTag(State::Holding) && !ASC->HasMatchingGameplayTag(State::BlockSprint));
		Prop->Destroy();
		Step(110);
		Obstacle->Destroy();
	}
	Player->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
	Step(10);
	Chair = PickUp(TEXT("Chair"));
	if (!Chair) return false;
	Chair->Destroy();
	Step(4);
	TestTrue(TEXT("Destroying the held item ends the interaction and removes speed restrictions"),
		!Carry->GetHeldItem() && !ASC->HasMatchingGameplayTag(State::Interacting) && !ASC->HasMatchingGameplayTag(State::Holding)
		&& !ASC->HasMatchingGameplayTag(State::BlockSprint) && FMath::IsNearlyEqual(Player->GetCharacterMovement()->MaxWalkSpeed, FreeSpeed));
	Chair = PickUp(TEXT("Chair"));
	if (!Chair) return false;
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	TestTrue(TEXT("Death cancels an active carry without leaving a speed effect or holding tag"),
		Mode && Mode->ConsumeInvestigator(Player) && !Carry->GetHeldItem() && Chair->Mesh->IsSimulatingPhysics()
		&& !ASC->HasMatchingGameplayTag(State::Holding) && !ASC->HasMatchingGameplayTag(State::BlockSprint)
		&& FMath::IsNearlyEqual(Player->GetCharacterMovement()->MaxWalkSpeed, FreeSpeed));
	TestEqual(TEXT("No impact event named the thrower as its source"), Misattributed, 0);
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
