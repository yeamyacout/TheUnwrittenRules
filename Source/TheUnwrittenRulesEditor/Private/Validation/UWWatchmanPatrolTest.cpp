#if WITH_DEV_AUTOMATION_TESTS

#include "AI/NavigationSystemBase.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"
#include "Anomalies/Watchman/Animation/UWWatchmanAnimation.h"
#include "Components/SkeletalMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "AssetCompilingManager.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

// 复用带一面墙和可通行街道的导航场地，两个测试各自拥有独立世界。
static bool BuildWatchmanNavigation(FAutomationTestBase& Checks, UWorld* World)
{
	// 临时世界独立构建导航，不依赖关卡内烘焙数据，也不改动项目的导航设置。
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode, nullptr, false);
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	auto* Bounds = World->SpawnActor<ANavMeshBoundsVolume>();
	if (!Nav || !Bounds)
	{
		Checks.AddError(TEXT("Watchman patrol requires a navigation system and bounds"));
		return false;
	}
	// 仅此单人测试世界使用普通寻路，避免销毁最后一块网格时人群管理器再查找替代网格。
	const auto* CrowdClass = FindFProperty<FSoftClassProperty>(Nav->GetClass(), TEXT("CrowdManagerClass"));
	if (!CrowdClass || Nav->IsTemplate() || Nav->GetWorld() != World || Nav->IsWorldInitDone())
	{
		Checks.AddError(TEXT("Expected an uninitialized navigation system for this test world"));
		return false;
	}
	CrowdClass->ClearValue_InContainer(Nav);

	// 导航体积读取所有组件的包围盒，无需创建或保存 BSP 笔刷。
	auto* Area = NewObject<UBoxComponent>(Bounds);
	Area->SetupAttachment(Bounds->GetRootComponent());
	Area->SetMobility(EComponentMobility::Static);
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetCanEverAffectNavigation(false);
	Area->InitBoxExtent(FVector(1150, 850, 350));
	Area->RegisterComponent();
	// 为导航和角色移动提供相同的静态碰撞几何。
	auto Box = [World](const FVector& Center, const FVector& Extent)
	{
		auto* Owner = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Owner);
		Owner->SetRootComponent(Shape);
		Shape->SetMobility(EComponentMobility::Static);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->InitBoxExtent(Extent);
		Shape->SetWorldLocation(Center);
		Shape->RegisterComponent();
	};
	Box(FVector(0, 0, -40), FVector(1200, 900, 40));
	Box(FVector(0, 0, 130), FVector(50, 165, 130));
	auto* Data = Nav->CreateNavigationDataInstanceInLevel(Nav->GetDefaultSupportedAgentConfig(), World->PersistentLevel);
	if (!Checks.TestNotNull(TEXT("Temporary navigation data"), Data))
	{
		return false;
	}
	Data->MarkRequiresInitialRebuild();
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
	Data->EnsureBuildCompletion();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanPatrolTest, "TheUnwrittenRules.Anomalies.Watchman.Patrol",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 用真实路线、巡夜人和临时导航网格验证控制点顺序、绕障、倾听及继续巡逻。
bool FUWWatchmanPatrolTest::RunTest(const FString& Parameters)
{
	auto* RouteClass = LoadClass<AUWPatrolRoute>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_PatrolRoute.BP_PatrolRoute_C"));
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr, TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	FTestWorldWrapper Test;
	if (!RouteClass || !WatchmanClass || !ModeClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Cannot load Watchman patrol Blueprints or create test world"));
		return false;
	}
	auto* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	const TArray<FVector> Stops = { FVector(440, 0, 0), FVector(440, 440, 0), FVector(0, 440, 0) };
	auto* Route = World->SpawnActor<AUWPatrolRoute>(RouteClass, Stops[0], FRotator(0, 90, 0));
	if (!Route || !Route->Route)
	{
		AddError(TEXT("BP_PatrolRoute needs a spline"));
		return false;
	}

	// 用平移并旋转过的关卡实例，避免把样条局部坐标误当成世界坐标。
	const TArray<FVector> Local = { FVector::ZeroVector, FVector(440, 0, 0), FVector(440, 440, 0) };
	Route->Route->SetSplinePoints(Local, ESplineCoordinateSpace::Local);
	// 开放路线应在端点直接折返，闭合路线应从末点回到起点。
	auto CheckSequence = [&](bool bClosed, const TArray<int32>& Expected)
	{
		Route->Route->SetClosedLoop(bClosed);
		int32 Cursor = 0;
		for (const int32 Index : Expected)
		{
			FVector Point;
			if (!Route->NextStop(Cursor, Point) || !Point.Equals(Stops[Index], .01))
			{
				return false;
			}
		}
		return true;
	};
	TestTrue(TEXT("A closed spline loops without duplicating the end"), CheckSequence(true, {0, 1, 2, 0, 1, 2, 0}));
	TestTrue(TEXT("An open spline reverses at both ends"), CheckSequence(false, {0, 1, 2, 1, 0, 1, 2}));

	if (!BuildWatchmanNavigation(*this, World)) return false;

	// 在 BeginPlay 前指定实例路线，之后完全由行为树决定何时移动和停下。
	const FVector Start(-440, 0, 0);
	auto* Body = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, Start + FVector(0, 0, 115), FRotator::ZeroRotator);
	auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
	if (!Rule)
	{
		AddError(TEXT("BP_Watchman needs a Watchman rule component"));
		return false;
	}
	Rule->PatrolRoute = Route;
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(840, -580, 100), FRotator::ZeroRotator);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	auto* AI = Cast<AUWWatchmanAIController>(Body->GetController());
	auto* Board = AI ? AI->GetBlackboardComponent() : nullptr;
	auto* Definition = Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition);
	if (!Board || !Definition || !Body->AnomalyComponent->IsAnomalyReady() || Rule->PatrolRoute != Route)
	{
		AddError(TEXT("The placed Watchman must retain its route and start its behavior tree"));
		return false;
	}
	const auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, Start, Stops[0], Body);
	if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 3)
	{
		AddError(TEXT("The temporary navigation mesh must provide a complete path around the wall"));
		return false;
	}

	const auto* Anim = Cast<UUWWatchmanAnimInstance>(Body->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("Live Watchman animation instance"), Anim))
	{
		return false;
	}
	const auto* Falloff = Definition->FootstepAttenuation.Get();
	TestTrue(TEXT("Footsteps have a separate directional, occluded sound profile"),
		Falloff && Falloff != Definition->Attenuation.Get() && Falloff->Attenuation.bSpatialize && Falloff->Attenuation.bEnableOcclusion);
	TestTrue(TEXT("Both Watchman gaits have sound variations"),
		Definition->WalkFootsteps.Num() > 1 && Definition->RunFootsteps.Num() > 1
		&& !Definition->WalkFootsteps.Contains(nullptr) && !Definition->RunFootsteps.Contains(nullptr));
	int32 Steps[2][2]{};
	// 从真实混合空间的通知队列统计左右脚，检测走跑切换后通知缺失或同帧双响。
	auto CountSteps = [&]()
	{
		int32 ThisFrame = 0;
		for (const auto& Ref : Anim->NotifyQueue.AnimNotifies)
		{
			const auto* Event = Ref.GetNotify();
			const auto* Foot = Event ? Cast<UUWAnimNotify_WatchmanFootstep>(Event->Notify.Get()) : nullptr;
			if (Foot)
			{
				++Steps[Foot->bRunning][Foot->bRightFoot];
				++ThisFrame;
			}
		}
		TestTrue(TEXT("Only one foot strikes at once"), ThisFrame < 2);
	};

	constexpr float Step = 1.f / 30.f;
	const int32 FrameLimit = FMath::CeilToInt((Path->GetPathLength() / Definition->PatrolSpeed + 5.0) / Step);
	bool bFollowing = false;
	double Detour = 0;
	for (int32 Frame = 0; Frame < FrameLimit && Rule->State != EUWWatchmanState::Listen; ++Frame)
	{
		Test.TickTestWorld(Step);
		CountSteps();
		bFollowing |= AI->GetMoveStatus() == EPathFollowingStatus::Moving;
		Detour = FMath::Max(Detour, FMath::Abs(Body->GetActorLocation().Y));
	}
	TestTrue(TEXT("Patrol animation fires both walking feet"), Steps[0][0] > 0 && Steps[0][1] > 0);
	const FVector Arrival = Body->GetActorLocation();
	if (!TestTrue(TEXT("The tree follows a path around the wall and listens at the first stop"),
		bFollowing && Detour > 165.0 && FVector::Dist2D(Arrival, Stops[0]) < 100.0
		&& Board->GetValueAsVector(TEXT("PatrolLocation")).Equals(Stops[0], 1.0)
		&& Rule->State == EUWWatchmanState::Listen
		&& Board->GetValueAsEnum(TEXT("State")) == static_cast<uint8>(EUWWatchmanState::Listen)))
	{
		return false;
	}

	// 上层没有对应导航时，不能将声源误投到脚下。
	const FAIMoveRequest Upstairs(Stops[0] + FVector(0, 0, 230));
	TestTrue(TEXT("An unsupported upper floor is not projected onto the street"),
		AI->MoveTo(Upstairs).Code == EPathFollowingRequestResult::Failed);

	// 等待真实倾听定时器结束，验证期间没有提前向下一站移动。
	const double ListenStart = World->GetTimeSeconds();
	double MaxDrift = 0;
	const int32 ListenLimit = FMath::CeilToInt((Definition->ListenMax + .5f) / Step);
	for (int32 Frame = 0; Frame < ListenLimit && Rule->State == EUWWatchmanState::Listen; ++Frame)
	{
		Test.TickTestWorld(Step);
		MaxDrift = FMath::Max(MaxDrift, FVector::Dist2D(Arrival, Body->GetActorLocation()));
	}
	const double Duration = World->GetTimeSeconds() - ListenStart;
	TestTrue(TEXT("The Watchman stands still for its configured listening interval"),
		MaxDrift < 10.0 && Duration >= Definition->ListenMin - Step * 2 && Duration <= Definition->ListenMax + Step * 2);
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Test.TickTestWorld(Step);
	}
	TestTrue(TEXT("The patrol resumes toward the second point without manual intervention"),
		Rule->State == EUWWatchmanState::Patrol && Board->GetValueAsVector(TEXT("PatrolLocation")).Equals(Stops[1], 1.0)
		&& AI->GetMoveStatus() == EPathFollowingStatus::Moving && Body->GetActorLocation().Y > Arrival.Y + 30.0);

	// 同一个责任人隔墙制造多处声音，巡夜人只能去发声位置，不能直接寻路到责任人。
	auto* PC = World->SpawnActor<APlayerController>();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	if (!PC || !Mode)
	{
		AddError(TEXT("Cannot spawn a controlled investigator for the hunt"));
		return false;
	}
	PC->SetAsLocalPlayerController();
	Mode->RestartPlayer(PC);
	auto* Source = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
	if (!TestNotNull(TEXT("Remote noise instigator"), Source))
	{
		return false;
	}
	// 以真实听觉事件触发警告与追击。
	auto Lure = [Source](const FVector& Location)
	{
		UUWNoiseLibrary::ReportGameplayNoise(Source, Location, UWGameplayTags::Noise::Movement::Sprint, .8f, 3200.f);
	};
	const FVector Door(-40, 0, 80);
	Lure(Door);
	for (int32 Frame = 0; Frame < 48; ++Frame)
	{
		Test.TickTestWorld(Step);
	}
	TestTrue(TEXT("A noise inside the door edge interrupts patrol and starts an investigation"),
		Rule->State == EUWWatchmanState::Alert && Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(Door, 1.)
		&& AI->GetMoveStatus() == EPathFollowingStatus::Moving);
	// 跑动时改变声源方向并持续更新，追猎应绕墙改道而非卡在旧目标。
	double PeakSpeed = 0.;
	double WallClearance = 0.;
	const FVector LastSound(-720, 480, 0);
	for (int32 Frame = 0; Frame < 135; ++Frame)
	{
		if (Frame == 0)
		{
			Lure(FVector(-540, -450, 0));
		}
		else if (Frame <= 42 && Frame % 7 == 0)
		{
			Lure(LastSound + FVector((42 - Frame) * 6, 0, 0));
		}
		Test.TickTestWorld(Step);
		CountSteps();
		PeakSpeed = FMath::Max(PeakSpeed, Body->GetVelocity().Size2D());
		const FVector Here = Body->GetActorLocation();
		if (FMath::Abs(Here.X) < 50.)
		{
			WallClearance = FMath::Max(WallClearance, FMath::Abs(Here.Y));
		}
	}
	TestTrue(TEXT("Pursuit animation fires both running feet"), Steps[1][0] > 0 && Steps[1][1] > 0);
	AddInfo(FString::Printf(TEXT("Watchman foot notifies walk L/R %d/%d, run L/R %d/%d"), Steps[0][0], Steps[0][1], Steps[1][0], Steps[1][1]));
	const double Remaining = FVector::Dist2D(Body->GetActorLocation(), LastSound);
	AddInfo(FString::Printf(TEXT("Pursuit peak %.1f cm/s, wall clearance %.1f cm, remaining %.1f cm"), PeakSpeed, WallClearance, Remaining));
	TestTrue(TEXT("Repeated footsteps redirect a faster hunt around the wall to the last sound, not the actor"),
		Rule->State == EUWWatchmanState::Hunt && PeakSpeed > 470. && WallClearance > 165. && Remaining < 100.
		&& Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(LastSound, 1.)
		&& Board->GetValueAsObject(TEXT("Target")) == Source);

	// 将已标记的玩家放入呼吸范围。此后完全通过真实移动和冲刺输入躲第一棍，再步行逃跑。
	Source->SetActorLocation(Body->GetActorLocation() + FVector(210, 0, 0));
	int32 FirstSwing = INDEX_NONE;
	int32 WalkSwing = INDEX_NONE;
	double PeakWalk = 0.;
	double PeakSprint = 0.;
	int32 Frame = 0;
	for (; Frame < 165 && !Source->IsConsumed(); ++Frame)
	{
		Source->AddMovementInput(FVector::ForwardVector, 1.f, true);
		if (FirstSwing == INDEX_NONE && Rule->State == EUWWatchmanState::Execute)
		{
			FirstSwing = Frame;
			Source->SetAbilityInput(UWGameplayTags::Input::Sprint, true);
		}
		else if (FirstSwing != INDEX_NONE && Frame == FirstSwing + 10)
		{
			Source->SetAbilityInput(UWGameplayTags::Input::Sprint, false);
		}
		Test.TickTestWorld(Step);
		const double Speed = Source->GetVelocity().Size2D();
		if (FirstSwing != INDEX_NONE && Frame < FirstSwing + 10)
		{
			PeakSprint = FMath::Max(PeakSprint, Speed);
		}
		if (FirstSwing != INDEX_NONE && Frame > FirstSwing + 22 && !Source->IsConsumed())
		{
			PeakWalk = FMath::Max(PeakWalk, Speed);
			if (WalkSwing == INDEX_NONE && Rule->State == EUWWatchmanState::Execute)
			{
				WalkSwing = Frame;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Evade at %d, next swing at %d, hit at %d, peak sprint %.1f, peak walk %.1f"),
		FirstSwing, WalkSwing, Source->IsConsumed() ? Frame : INDEX_NONE, PeakSprint, PeakWalk));
	TestTrue(TEXT("A prompt sprint dodges the first swing and pursuit resumes"),
		FirstSwing != INDEX_NONE && PeakSprint > 440. && WalkSwing != INDEX_NONE);
	TestTrue(TEXT("Continuing to walk at normal speed cannot kite the Watchman indefinitely"),
		WalkSwing != INDEX_NONE && PeakWalk > 230. && PeakWalk < 250. && Source->IsConsumed());
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanInvestigationTest, "TheUnwrittenRules.Anomalies.Watchman.Investigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 通过真实听觉、导航、行为树服务和敲棍能力检查物品诱导和调查时的近身呼吸。
bool FUWWatchmanInvestigationTest::RunTest(const FString& Parameters)
{
	using EState = EUWWatchmanState;
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr, TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	FTestWorldWrapper Test;
	if (!WatchmanClass || !ModeClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Cannot create Watchman investigation world"));
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	if (!World->GetAISystem()) World->CreateAISystem();
	if (!BuildWatchmanNavigation(*this, World)) return false;
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(-620, -620, 100), FRotator::ZeroRotator);
	auto* Body = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, FVector(-620, -460, 115), FRotator::ZeroRotator);
	auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (!TestNotNull(TEXT("Watchman rule"), Rule) || !Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	auto* AI = Cast<AUWWatchmanAIController>(Body->GetController());
	auto* Board = AI ? AI->GetBlackboardComponent() : nullptr;
	auto* Definition = Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition);
	auto* PC = World->SpawnActor<APlayerController>();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	auto* Prop = World->SpawnActor<AActor>();
	if (!Board || !Definition || !PC || !Mode || !Prop)
	{
		AddError(TEXT("Missing Watchman investigation fixture"));
		return false;
	}
	PC->SetAsLocalPlayerController();
	Mode->RestartPlayer(PC);
	auto* Player = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
	if (!TestNotNull(TEXT("Live investigator"), Player)) return false;
	TestTrue(TEXT("Investigation has its own two metre radius and listens for three to five seconds"),
		Definition->InvestigationBreathRadius == 200.f && Definition->ListenMin == 3.f && Definition->ListenMax == 5.f);

	constexpr float Step = 1.f / 30.f;
	// 推动临时世界，所有状态切换均由真实的感知回调、行为树和动画通知触发。
	auto Tick = [&](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; ++Frame) Test.TickTestWorld(Step);
	};
	// 用与石块相同的碰撞声音参数模拟落地，避免用物体当前位置代替撞击点。
	auto Impact = [](AActor* Source, const FVector& Point)
	{
		UUWNoiseLibrary::ReportGameplayNoise(Source, Point, UWGameplayTags::Noise::Interaction::Impact, .6f, 1800.f);
	};
	// 获取黑板上的实际责任目标。
	auto Target = [&]() { return Board->GetValueAsObject(TEXT("Target")); };
	// 检查途中不会确认责任人，到达后才进入专用静听阶段。
	auto Arrive = [&](const FVector& Point)
	{
		bool bMoved = false;
		for (int32 Frame = 0; Frame < 240; ++Frame)
		{
			Tick(1);
			if (Target() || Board->GetValueAsBool(TEXT("NeedsWarning")) || Board->GetValueAsBool(TEXT("Acting"))) return false;
			if (Rule->State == EState::InvestigateListen)
			{
				return bMoved && FVector::Dist2D(Body->GetActorLocation(), Point) < 100.;
			}
			bMoved |= Rule->State == EState::Investigate && AI->GetMoveStatus() == EPathFollowingStatus::Moving
				&& Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(Point, 1.);
		}
		return false;
	};

	// 普通倾听时调查员离巡夜人仅 1.6 米，碰撞声应将其引走，不能提前发现调查员。
	Tick(15);
	const FVector East(620, -460, 4);
	TestTrue(TEXT("Normal listening ignores an unmarked nearby investigator"),
		!Target() && FVector::Dist2D(Body->GetActorLocation(), Player->GetActorLocation()) < 200.);
	// 第一声尚在寻路时，第二声应将调查位置更新到最新落点。
	Impact(Prop, FVector(-620, 300, 4));
	Tick(10);
	TestTrue(TEXT("The first impact starts moving without exposing the nearby player"),
		Rule->State == EState::Investigate && !Target() && AI->GetMoveStatus() == EPathFollowingStatus::Moving);
	Impact(Prop, East);
	if (!TestTrue(TEXT("A plain actor impact attracts the tree to the landing point without a warning"), Arrive(East))) return false;
	const FVector Arrival = Body->GetActorLocation();
	const double ListenStart = World->GetTimeSeconds();

	// 静听时把无声的调查员放在薄墙背后，再撤掉墙并放到两米以外。
	auto* Wall = World->SpawnActor<AActor>();
	auto* Screen = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Screen);
	Screen->SetCanEverAffectNavigation(false);
	Screen->SetCollisionProfileName(TEXT("BlockAll"));
	Screen->InitBoxExtent(FVector(110, 4, 150));
	Screen->SetWorldLocation(Arrival + FVector(0, 80, 0));
	Screen->RegisterComponent();
	Player->SetActorLocation(Arrival + FVector(0, 165, 2));
	Tick(18);
	TestTrue(TEXT("A wall hides a breathing investigator at 1.65 metres"), Rule->State == EState::InvestigateListen && !Target());
	Player->SetActorLocation(Arrival + FVector(0, 235, 2));
	Wall->Destroy();
	while (Rule->State == EState::InvestigateListen && World->GetTimeSeconds() - ListenStart < 6.) Tick(1);
	const double Duration = World->GetTimeSeconds() - ListenStart;
	AddInfo(FString::Printf(TEXT("Item investigation arrived %.1f cm from impact and listened %.2f s"),
		FVector::Dist2D(Arrival, East), Duration));
	TestTrue(TEXT("Unmarked breathing outside two metres does not interrupt the full stationary listen"),
		Duration >= Definition->ListenMin - 2 * Step && Duration <= Definition->ListenMax + .2
		&& FVector::Dist2D(Arrival, Body->GetActorLocation()) < 15. && !Target()
		&& (Rule->State == EState::Patrol || Rule->State == EState::Listen));

	// 主动违规会被警告。宽限期后再次投掷只能调查，后续真实违规仍使用原记录。
	Player->SetActorLocation(FVector(-820, -460, 92));
	// 用冲刺声触发一次真正的违规。
	auto Violate = [Player]()
	{
		UUWNoiseLibrary::ReportGameplayNoise(Player, Player->GetActorLocation(), UWGameplayTags::Noise::Movement::Sprint, .8f, 3200.f);
	};
	Violate();
	Tick(65);
	TestTrue(TEXT("The first real footstep warns the player"), Rule->State == EState::Alert && Target() == Player);
	const FVector Other(800, -460, 4);
	Impact(Player, Other);
	Tick(10);
	TestTrue(TEXT("An impact reported by a warned investigator does not escalate the warning"),
		Rule->State == EState::Investigate && !Target() && Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(Other, 1.));
	Violate();
	Tick(10);
	TestTrue(TEXT("The next genuine violation still uses the prior warning"), Rule->State == EState::Hunt && Target() == Player);
	Impact(Prop, East);
	Tick(10);
	TestTrue(TEXT("A far silent marked target can be distracted by a fresh impact"),
		Rule->State == EState::Investigate && !Target() && Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(East, 1.));
	Tick(FMath::CeilToInt((Definition->LoseTrailAfter + .5f) / Step));
	if (!TestTrue(TEXT("Quiet time clears the previous hunt"), !Target() && !Player->IsConsumed())) return false;

	// 不可达的高空声源不能使巡夜人一直原地调查或提前静听。
	Impact(Prop, FVector(80, -460, 600));
	Tick(24);
	TestTrue(TEXT("An unreachable impact is abandoned without starting a listen"),
		!Target() && (Rule->State == EState::Listen || Rule->State == EState::Patrol));

	// 调查员蹲在落点上也要允许巡夜人靠近并开始辨认呼吸，不能依赖两个胶囊重叠。
	const FVector Occupied(20, -460, 4);
	Player->SetActorLocation(Occupied + FVector(0, 0, 88));
	Player->SetAbilityInput(UWGameplayTags::Input::Crouch, true);
	Tick(12);
	if (!TestTrue(TEXT("Investigator is crouched at the next impact"), Player->bIsCrouched)) return false;
	Impact(Prop, Occupied);
	bool bWarnedAtImpact = false;
	for (int32 Frame = 0; Frame < 150; ++Frame)
	{
		Tick(1);
		if (Target() == Player && Rule->State == EState::Alert && Board->GetValueAsBool(TEXT("Acting")))
		{
			bWarnedAtImpact = true;
			break;
		}
	}
	const double Gap = FVector::Dist2D(Body->GetActorLocation(), Occupied);
	AddInfo(FString::Printf(TEXT("Occupied impact: gap %.1f cm, warning %d, state %d"), Gap, bWarnedAtImpact, int32(Rule->State)));
	TestTrue(TEXT("Breathing alerts the Watchman when a crouching investigator occupies the impact point"),
		bWarnedAtImpact && Gap < 100.);
	Player->SetActorLocation(FVector(-820,-460,56));
	Player->SetAbilityInput(UWGameplayTags::Input::Crouch, false);
	bool bHunted = false;
	for (int32 Frame = 0; Frame < FMath::CeilToInt((Definition->WarningWindow + 2.5f) / Step); ++Frame)
	{
		Tick(1);
		bHunted |= Rule->State == EState::Hunt || Rule->State == EState::Execute;
	}
	TestTrue(TEXT("Leaving the listening area during the warning prevents escalation"),
		!bHunted && !Player->IsConsumed() && !Target());

	// 到达新落点后才靠近，保持静止并等真实警告和宽限期结束。
	const FVector West(-340, -460, 4);
	Impact(Prop, West);
	if (!TestTrue(TEXT("A second investigation can start after the first expires"), Arrive(West))) return false;
	Player->SetActorLocation(Body->GetActorLocation() + FVector(0, 165, 2));
	double WarningAt = -1.;
	for (int32 Frame = 0; Frame < 110 && Rule->State != EState::Hunt && Rule->State != EState::Execute; ++Frame)
	{
		Tick(1);
		if (WarningAt < 0. && Board->GetValueAsBool(TEXT("Acting")) && Target() == Player)
		{
			WarningAt = World->GetTimeSeconds();
		}
	}
	TestTrue(TEXT("Nearby breathing first triggers a warning and only persistent breathing escalates after grace"),
		WarningAt > 0. && World->GetTimeSeconds() - WarningAt >= Definition->WarningGrace - Step
		&& (Rule->State == EState::Hunt || Rule->State == EState::Execute) && Target() == Player);
	Impact(Prop, East);
	Tick(4);
	TestTrue(TEXT("A marked investigator breathing at close range takes priority over an item"),
		(Rule->State == EState::Hunt || Rule->State == EState::Execute) && Target() == Player);
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
