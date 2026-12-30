#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanLifecycleTest, "TheUnwrittenRules.Anomalies.Watchman.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 在临时世界使用真实听觉、黑板和巡夜人蓝图，验证接管、死亡及原地复活。
bool FUWWatchmanLifecycleTest::RunTest(const FString& Parameters)
{
	auto* Class = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* SharedDefinition = LoadObject<UUWWatchmanDefinition>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Data/DA_Watchman.DA_Watchman"));
	auto* SourceClass = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyPawn.BP_AnomalyPawn_C"));
	auto* LampClass = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Blueprints/BP_FeedingLamp.BP_FeedingLamp_C"));
	const auto* LampDefinition = LampClass ? LampClass->GetDefaultObject<AUWAnomalyPawn>()->AnomalyDefinition.Get() : nullptr;
	FTestWorldWrapper Test;
	if (!Class || !SharedDefinition || !LampDefinition || !SourceClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Cannot load Watchman fixtures or create test world"));
		return false;
	}
	auto* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	if (!World->GetAISystem() || !Test.BeginPlayInTestWorld())
	{
		AddError(TEXT("Watchman test requires a running AI world"));
		Test.ForwardErrorMessages(this);
		return false;
	}

	// 设计师会临时对调两者等级来测试死亡。只在测试世界构造“声源 > 巡夜人 > 灯”的前提。
	auto* Definition = DuplicateObject<UUWWatchmanDefinition>(SharedDefinition, World);
	Definition->AnomalySetup.AnomalyLevel = LampDefinition->AnomalySetup.AnomalyLevel + 1;
	AddInfo(FString::Printf(TEXT("Shared levels: Watchman %d, lamp %d. Temporary Watchman level: %d"),
		SharedDefinition->AnomalySetup.AnomalyLevel, LampDefinition->AnomalySetup.AnomalyLevel, Definition->AnomalySetup.AnomalyLevel));
	// 临时地面承接角色和掉落的警棍，固定型怪异只用作可追踪的独立声源。
	auto* Floor = World->SpawnActor<AActor>();
	auto* Shape = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Shape);
	Shape->InitBoxExtent(FVector(2500, 2500, 10));
	Shape->SetCollisionProfileName(TEXT("BlockAll"));
	Shape->SetWorldLocation(FVector(0, 0, -10));
	Shape->RegisterComponent();
	const FTransform Pose(FVector(300, 0, 90));
	auto* Source = World->SpawnActorDeferred<AUWAnomalyPawn>(SourceClass, Pose);
	if (!TestNotNull(TEXT("Noise source"), Source))
	{
		return false;
	}
	Source->AnomalyDefinition = NewObject<UUWAnomalyDefinition>(Source);
	Source->AnomalyDefinition->AnomalySetup.AnomalyLevel = Definition->AnomalySetup.AnomalyLevel + 1;
	Source->FinishSpawning(Pose);
	// 固定怪异基类只有场景根，给测试替身添加可被警棍扫到的实体。
	auto* HurtBody = NewObject<UCapsuleComponent>(Source);
	HurtBody->SetupAttachment(Source->GetRootComponent());
	HurtBody->InitCapsuleSize(40.f, 90.f);
	HurtBody->SetCollisionProfileName(TEXT("Pawn"));
	HurtBody->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HurtBody->RegisterComponent();
	auto* Route = World->SpawnActor<AUWPatrolRoute>();
	const FTransform WatchmanPose(FVector(0, 0, 120));
	auto* Body = World->SpawnActorDeferred<AUWAnomalyCharacter>(Class, WatchmanPose);
	if (!TestNotNull(TEXT("Watchman"), Body))
	{
		return false;
	}
	Body->AnomalyDefinition = Definition;
	Body->FinishSpawning(WatchmanPose);
	auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
	auto* AI = Body ? Cast<AUWWatchmanAIController>(Body->GetController()) : nullptr;
	if (!Rule || !AI || !Route || Body->AnomalyDefinition != Definition || !Body->AnomalyComponent->IsAnomalyReady()
		|| !Source->AnomalyComponent->CanParticipateInConflict())
	{
		AddError(TEXT("BP_Watchman needs its definition, rule, active controller and a valid noise source"));
		return false;
	}
	auto* Ears = AI->GetAIPerceptionComponent();
	auto* Board = AI->GetBlackboardComponent();
	auto* Baton = Cast<UStaticMeshComponent>(Body->FindComponentByTag(UStaticMeshComponent::StaticClass(), TEXT("WatchmanBaton")));
	if (!Board || !Baton || !Ears || !Ears->IsSenseEnabled(UAISense_Hearing::StaticClass()))
	{
		AddError(TEXT("Watchman must start with a blackboard, baton and enabled hearing"));
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();

	// 推进真实的感知分发、行为树和计时器。
	auto Advance = [&](int32 Frames)
	{
		for (int32 Step = 0; Step < Frames; ++Step)
		{
			Test.TickTestWorld(1.f / 60.f);
		}
	};
	// 仅通过公共声音入口刺激监听器，避免直接调用规则组件而漏掉感知注册错误。
	auto Report = [&](AActor* Sender, FVector Location, float Strength)
	{
		UUWNoiseLibrary::ReportGameplayNoise(Sender, Location, UWGameplayTags::Noise::Movement::Sprint,
			Strength, FMath::Max(Definition->HearingRadius, Definition->WakeRadius) + 500.f);
	};
	Advance(24);
	Report(Source, Pose.GetLocation(), Definition->NoiseThreshold);
	Advance(5);
	TestTrue(TEXT("Initial hearing sets the source and the sound location"),
		Ears->GetActorInfo(*Source) && Board->GetValueAsObject(TEXT("Target")) == Source
		&& Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(Pose.GetLocation(), 1.0));

	// 为上一任控制状态填入所有动作键，确保重用同一黑板时不继承旧决策。
	Board->SetValueAsVector(TEXT("PatrolLocation"), FVector(600, 0, 0));
	Board->SetValueAsBool(TEXT("Acting"), true);
	Board->SetValueAsBool(TEXT("NeedsWarning"), true);
	Board->SetValueAsBool(TEXT("CanExecute"), true);
	Board->SetValueAsEnum(TEXT("State"), static_cast<uint8>(EUWWatchmanState::Execute));
	AI->UnPossess();
	TestTrue(TEXT("Release clears hearing memory and all Watchman blackboard keys"),
		!Ears->IsRegistered() && !Ears->GetActorInfo(*Source) && !Board->GetValueAsObject(TEXT("Target"))
		&& !Board->IsVectorValueSet(TEXT("LastHeardLocation")) && !Board->IsVectorValueSet(TEXT("PatrolLocation"))
		&& !Board->GetValueAsBool(TEXT("Acting")) && !Board->GetValueAsBool(TEXT("NeedsWarning"))
		&& !Board->GetValueAsBool(TEXT("CanExecute"))
		&& Board->GetValueAsEnum(TEXT("State")) == static_cast<uint8>(EUWWatchmanState::Patrol));
	AI->Possess(Body);
	Advance(8);
	Board = AI->GetBlackboardComponent();
	if (!Board || !Body->AnomalyComponent->IsAnomalyReady() || !Ears->IsRegistered()
		|| !Ears->IsSenseEnabled(UAISense_Hearing::StaticClass()) || Board->GetValueAsObject(TEXT("Target")))
	{
		AddError(TEXT("Repossessing a ready Watchman must restart hearing with an empty target"));
		return false;
	}
	const FVector NewSound(0, 300, 90);
	Report(Source, NewSound, Definition->NoiseThreshold);
	Advance(5);
	TestTrue(TEXT("Fresh noise reacquires the source at its new sound position"),
		Ears->GetActorInfo(*Source) && Board->GetValueAsObject(TEXT("Target")) == Source
		&& Board->GetValueAsVector(TEXT("LastHeardLocation")).Equals(NewSound, 1.0));

	Rule->PatrolRoute = Route;
	const TWeakObjectPtr<AUWAnomalyCharacter> Original(Body);
	const FVector DeathLocation = Body->GetActorLocation();
	// 在警戒期内让上位怪异再次发声，实际的处决能力应通过通用冲突裁决器被反杀。
	Advance(FMath::CeilToInt((Definition->WarningMontage->GetPlayLength() + Definition->WarningGrace) * 60.f));
	Source->SetActorLocation(DeathLocation + FVector(Definition->SwingRadius - 5.f, 0, 0));
	Report(Source, Source->GetActorLocation(), Definition->NoiseThreshold);
	Advance(FMath::CeilToInt(Definition->ExecutionMontage->GetPlayLength() * 60.f));
	if (!TestTrue(TEXT("Attacking the higher source triggers ordinary counter-death"),
		Body->AnomalyComponent->IsAnomalyDead() && !Source->AnomalyComponent->IsAnomalyDead()))
	{
		return false;
	}
	Advance(2);
	const FVector Rest = Baton->GetComponentLocation();
	TestTrue(TEXT("The body stops and leaves the listening baton on the ground"),
		Body->AnomalyComponent->IsAnomalyDead() && !Rule->bPermanentlyDead && !Body->GetActorEnableCollision()
		&& !Body->GetMesh()->IsVisible() && Baton->IsVisible() && FMath::Abs(Rest.Z) < 10.0
		&& !Rule->IsComponentTickEnabled() && Ears->IsRegistered());

	// 确认弱声和自身声音都实际到达了听觉组件，但不能启动复活。
	Ears->ForgetActor(Source);
	Report(Source, Rest, Definition->WakeThreshold * .5f);
	Advance(6);
	TestTrue(TEXT("A faint sound is heard but cannot wake the baton"), Ears->GetActorInfo(*Source) && !Rule->bReviving);
	Report(Body, Rest, Definition->WakeThreshold);
	Advance(6);
	TestTrue(TEXT("Its own loud sound cannot wake the baton"), Ears->GetActorInfo(*Body) && !Rule->bReviving);
	Report(Source, Rest + FVector(Definition->WakeRadius + 50.f, 0, 0), Definition->WakeThreshold);
	Advance(6);
	TestFalse(TEXT("Loud noise outside the wake radius is ignored"), Rule->bReviving);

	Report(Source, Rest, Definition->WakeThreshold);
	Advance(6);
	TestTrue(TEXT("A nearby loud noise starts the visible rattle before revival"),
		Rule->bReviving && Rule->IsComponentTickEnabled() && !Baton->GetComponentLocation().Equals(Rest, .01));
	Report(Source, Rest, Definition->WakeThreshold);
	// 复活位置暂时被占用时保持震动，释放原位后再生成。
	auto* Obstacle = World->SpawnActor<AActor>();
	auto* Block = NewObject<UBoxComponent>(Obstacle);
	Obstacle->SetRootComponent(Block);
	Block->InitBoxExtent(FVector(40, 40, 45));
	Block->SetCollisionProfileName(TEXT("BlockAll"));
	Block->SetWorldLocation(DeathLocation);
	Block->RegisterComponent();
	Advance(FMath::CeilToInt(Definition->RevivalDelay * 60.f) + 6);
	if (!TestTrue(TEXT("Blocked revival waits on the original spot"), Original.IsValid() && Rule->bReviving && Rule->IsComponentTickEnabled()))
	{
		return false;
	}
	Obstacle->Destroy();
	Advance(36);
	AUWAnomalyCharacter* Fresh = nullptr;
	int32 Count = 0;
	for (TActorIterator<AUWAnomalyCharacter> It(World, Class); It; ++It)
	{
		Fresh = *It;
		++Count;
	}
	auto* FreshRule = UUWWatchmanComponent::FindWatchman(Fresh);
	TestTrue(TEXT("Repeated loud sounds yield exactly one new Watchman at the original spot with its instance route"),
		!Original.IsValid() && Count == 1 && FreshRule && FreshRule->PatrolRoute == Route
		&& Fresh->AnomalyDefinition == Definition && Fresh->AnomalyComponent->IsAnomalyReady()
		&& Fresh->GetActorEnableCollision() && Fresh->GetActorLocation().Equals(DeathLocation, 5.0)
		&& Fresh->GetController() != AI && Cast<AUWWatchmanAIController>(Fresh->GetController()));
	// 真实食人路灯尝试吞噬复活后的巡夜人，低等级的路灯应被反杀。
	if (Fresh)
	{
		const auto Spot = Fresh->GetActorLocation();
		auto* Lamp = World->SpawnActor<AUWAnomalyPawn>(LampClass, FVector(Spot.X, Spot.Y, 0), FRotator::ZeroRotator);
		TestTrue(TEXT("The revived Watchman retains its configured advantage over the actual lamp"),
			Lamp && Fresh->AnomalyComponent->GetAnomalyLevel() > Lamp->AnomalyComponent->GetAnomalyLevel());
		Advance(300);
		TestTrue(TEXT("The lower feeding lamp dies to the revived Watchman"),
			Lamp && Lamp->AnomalyComponent->IsAnomalyDead() && Fresh->AnomalyComponent->CanParticipateInConflict());
	}
	else
	{
		AddError(TEXT("Watchman and lamp required for hierarchy check"));
	}
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
