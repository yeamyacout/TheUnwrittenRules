#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"
#include "Anomalies/StreetLamp/UWFeedingLamp.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Player/Data/UWInvestigatorDefinition.h"
#include "Tests/AutomationCommon.h"
#include "Validation/UWAnomalyTestTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWAnomalyConflictTest, "TheUnwrittenRules.Anomalies.Conflict",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 在临时游戏世界验证同级抵消、上位保护、反杀例外和真实路灯蓝图。
bool FUWAnomalyConflictTest::RunTest(const FString& Parameters)
{
	using EResult = EUWAnomalyConflictResult;
	using FResolver = FUWAnomalyConflictResolver;
	auto* Fixed = LoadClass<AUWAnomalyPawn>(nullptr, TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyPawn.BP_AnomalyPawn_C"));
	auto* Mobile = LoadClass<AUWAnomalyCharacter>(nullptr, TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyCharacter.BP_AnomalyCharacter_C"));
	auto* LampClass = LoadClass<AUWAnomalyPawn>(nullptr, TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Blueprints/BP_FeedingLamp.BP_FeedingLamp_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr, TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	FTestWorldWrapper Test;
	if (!Fixed || !Mobile || !LampClass || !ModeClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Cannot load conflict test classes or world"));
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(0, 0, 100), FRotator::ZeroRotator);
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}

	// 单独创建临时定义，避免测试改写用户保存的路灯配置。
	auto SpawnFixed = [&](UClass* Class, int32 Level, double X, bool bCounter = true, bool bImmune = false)
	{
		const FTransform Pose(FVector(X, 0, 0));
		auto* Pawn = World->SpawnActorDeferred<AUWAnomalyPawn>(Class, Pose);
		if (Pawn)
		{
			auto* Definition = NewObject<UUWAnomalyDefinition>(Pawn);
			if (Pawn->AnomalyDefinition)
			{
				Definition->AnomalySetup = Pawn->AnomalyDefinition->AnomalySetup;
			}
			Definition->AnomalySetup.AnomalyLevel = Level;
			Definition->AnomalySetup.bCounterKill = bCounter;
			Definition->AnomalySetup.bIndestructible = bImmune;
			Pawn->AnomalyDefinition = Definition;
			Pawn->FinishSpawning(Pose);
		}
		return Pawn;
	};
	auto* A = SpawnFixed(Fixed, 3, 1000);
	auto* Peer = SpawnFixed(Fixed, 3, 1200);
	auto* Weak = SpawnFixed(Fixed, 1, 1400);
	auto* Diary = SpawnFixed(Fixed, 5, 1600, false, true);
	auto* LampActor = SpawnFixed(LampClass, 3, 4000);
	auto* Controller = World->SpawnActor<APlayerController>();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	if (!Mode || !Controller)
	{
		AddError(TEXT("Missing game mode or player controller"));
		return false;
	}
	Mode->RestartPlayer(Controller);
	auto* Player = Cast<AUWInvestigatorCharacter>(Controller->GetPawn());
	if (!A || !Peer || !Weak || !Diary || !LampActor || !Player)
	{
		AddError(TEXT("Failed to spawn conflict participants"));
		return false;
	}
	Player->GetCharacterMovement()->DisableMovement();
	TestTrue(TEXT("Self and null cannot be targeted"), FResolver::Resolve(A, { A, nullptr }).Result == EResult::Invalid);
	TestTrue(TEXT("Equal levels cancel"), FResolver::Resolve(A, { Peer }).Result == EResult::CancelledOut
		&& !A->AnomalyComponent->IsAnomalyDead() && !Peer->AnomalyComponent->IsAnomalyDead());
	for (const auto& Batch : { TArray<AActor*>{Player, Weak, Diary}, TArray<AActor*>{Diary, Weak, Player} })
	{
		TestTrue(TEXT("Stronger non-countering target shields both orders"), FResolver::Resolve(A, Batch).Result == EResult::CancelledOut
			&& !Player->IsConsumed() && !A->AnomalyComponent->IsAnomalyDead() && !Weak->AnomalyComponent->IsAnomalyDead());
	}
	Diary->Abilities->SetNumericAttributeBase(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute(), 1.f);
	const auto Mixed = FResolver::Resolve(A, { Peer, Weak, Weak, Diary });
	TestTrue(TEXT("Only weaker mortal target dies once"), Mixed.Result == EResult::TargetsKilled
		&& Mixed.KilledTargets.Num() == 1 && Mixed.KilledTargets[0] == Weak
		&& Weak->Abilities->HasMatchingGameplayTag(UWGameplayTags::State::Anomaly::Dead)
		&& !Diary->AnomalyComponent->IsAnomalyDead() && !Peer->AnomalyComponent->IsAnomalyDead());
	TestTrue(TEXT("Dead actors cannot attack or die again"), FResolver::Resolve(Weak, { Player }).Result == EResult::Invalid
		&& FResolver::Resolve(A, { Weak }).Result == EResult::Invalid);

	// 专属弱点独立于正面攻击，可反噬自身但不能绕过权限和不可消灭规则。
	TestFalse(TEXT("Weakness rejects a null victim"), FResolver::ResolveWeakness(nullptr, A));
	TestFalse(TEXT("Weakness rejects a missing cause"), FResolver::ResolveWeakness(Peer, nullptr));
	TestFalse(TEXT("Weakness cannot consume a player"), FResolver::ResolveWeakness(Player, A));
	TestFalse(TEXT("Indestructible anomaly resists its weakness"), FResolver::ResolveWeakness(Diary, Diary));
	TestFalse(TEXT("A normal kill cannot be repeated with a weakness"), FResolver::ResolveWeakness(Weak, A));
	{
		FTestWorldWrapper Other;
		if (!Other.CreateTestWorld(EWorldType::GamePreview))
		{
			Other.ForwardErrorMessages(this);
			return false;
		}
		auto* ForeignCause = Other.GetTestWorld()->GetWorldSettings();
		TestTrue(TEXT("Weakness rejects a cause from another world"),
			ForeignCause && !FResolver::ResolveWeakness(A, ForeignCause));
	}
	const ENetRole OriginalRole = A->GetLocalRole();
	A->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("A simulated proxy cannot die by weakness"), FResolver::ResolveWeakness(A, A));
	A->SetRole(OriginalRole);
	A->Abilities->SetNumericAttributeBase(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute(), 9.f);
	TestTrue(TEXT("Weakness bypasses level without a counter-kill"),
		FResolver::ResolveWeakness(A, Peer) && A->AnomalyComponent->IsAnomalyDead() && !Peer->AnomalyComponent->IsAnomalyDead());
	TestTrue(TEXT("Self-inflicted weakness deactivates the anomaly once"),
		FResolver::ResolveWeakness(Peer, Peer) && !FResolver::ResolveWeakness(Peer, Peer)
		&& Peer->Abilities->HasMatchingGameplayTag(UWGameplayTags::State::Anomaly::Dead)
		&& !Peer->AnomalyComponent->CanParticipateInConflict() && !Peer->GetActorEnableCollision());

	// 让移动型怪异独立触发预警，再让玩家进入并在截止前改变怪异当前等级。
	const FTransform Pose(FVector(4140, 0, 92));
	auto* Walker = World->SpawnActorDeferred<AUWAnomalyCharacter>(Mobile, Pose);
	if (!TestNotNull(TEXT("Mobile anomaly"), Walker))
	{
		return false;
	}
	Walker->AnomalyDefinition = NewObject<UUWAnomalyDefinition>(Walker);
	Walker->FinishSpawning(Pose);
	Walker->GetCharacterMovement()->DisableMovement();
	auto* Lamp = UUWFeedingLamp::FindLamp(LampActor);
	auto* AI = Cast<AAIController>(LampActor->GetController());
	if (!Lamp || !Lamp->GetFeedingAbility() || !AI || !AI->GetBlackboardComponent())
	{
		AddError(TEXT("Lamp missing its configured ability or AI"));
		return false;
	}
	const auto* Timing = Lamp->GetFeedingAbility().GetDefaultObject();
	// 按游戏帧推进预警和熄灯计时。
	auto Advance = [&](float Seconds)
	{
		for (int32 Step = 0; Step < FMath::CeilToInt(Seconds * 60.f); ++Step)
		{
			Test.TickTestWorld(1.f / 60.f);
		}
	};
	// 模拟已发生重叠但 GAS 尚未就绪，恢复时角色不再移动。
	Walker->AnomalyComponent->ShutdownAnomaly();
	Advance(.12f);
	TestTrue(TEXT("Uninitialized walker keeps sensing awake without starting a warning"),
		Lamp->IsComponentTickEnabled() && Lamp->Phase == EUWLampPhase::Lit && Lamp->SnapshotTargets().IsEmpty());
	Walker->AnomalyComponent->InitializeAnomaly(Walker->AnomalyDefinition);
	Advance(.12f);
	TestTrue(TEXT("Walker alone starts warning through Target"), Lamp->Phase == EUWLampPhase::Warning
		&& AI->GetBlackboardComponent()->GetValueAsObject(TEXT("Target")) == Walker);
	Player->SetActorLocation(FVector(3860, 0, 92));
	Walker->Abilities->SetNumericAttributeBase(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute(), 5.f);
	Advance(Timing->WarningSeconds + .1f);
	TestTrue(TEXT("Current higher level saves player and counter-kills the lamp"),
		!Player->IsConsumed() && !Walker->AnomalyComponent->IsAnomalyDead() && LampActor->AnomalyComponent->IsAnomalyDead());
	const int32 Cycle = Lamp->CycleNumber;
	Lamp->Relight();
	Advance(Timing->BlackoutSeconds + .2f);
	TestTrue(TEXT("Dead lamp stays dark and inactive"), Lamp->Beam->Intensity == 0 && !Lamp->IsComponentTickEnabled()
		&& Lamp->CycleNumber == Cycle && !LampActor->GetActorEnableCollision() && AI->GetBrainComponent() && !AI->GetBrainComponent()->IsRunning()
		&& !LampActor->Abilities->HasMatchingGameplayTag(UWGameplayTags::State::Anomaly::FeedingLamp::Active));
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWStartupRollbackTest, "TheUnwrittenRules.Player.StartupRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 用依赖灯具的能力制造启动失败，验证调查员和怪异都会撤销本次授予。
bool FUWStartupRollbackTest::RunTest(const FString& Parameters)
{
	auto* InvestigatorClass = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	auto* PawnClass = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyPawn.BP_AnomalyPawn_C"));
	auto* FeedingClass = LoadClass<UUWFeedingLampAbility>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Abilities/GA_FeedingLamp.GA_FeedingLamp_C"));
	FTestWorldWrapper Test;
	if (!InvestigatorClass || !PawnClass || !FeedingClass || !Test.CreateTestWorld(EWorldType::Game)
		|| !Test.BeginPlayInTestWorld())
	{
		AddError(TEXT("Cannot load startup rollback fixtures"));
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	const FTransform Pose(FVector(0, 0, 100));
	auto* Controller = World->SpawnActor<APlayerController>();
	auto* Player = World->SpawnActorDeferred<AUWInvestigatorCharacter>(InvestigatorClass, Pose);
	auto* Enemy = World->SpawnActorDeferred<AUWAnomalyPawn>(PawnClass, FTransform::Identity);
	if (!Controller || !Player || !Enemy || !Player->InvestigatorDefinition)
	{
		AddError(TEXT("Cannot spawn startup rollback fixtures"));
		return false;
	}
	Player->InvestigatorDefinition = DuplicateObject<UUWInvestigatorDefinition>(Player->InvestigatorDefinition, Player);
	auto& PlayerRow = Player->InvestigatorDefinition->InitialAbilities.AddDefaulted_GetRef();
	PlayerRow.Ability = FeedingClass;
	PlayerRow.bActivateOnSpawn = true;
	Player->FinishSpawning(Pose);
	auto* ASC = Player->GetAbilitySystemComponent();
	TestTrue(TEXT("Player has pending grants before possession"), ASC->GetActivatableAbilities().Num() > 1);
	AddExpectedError(TEXT("startup ability"), EAutomationExpectedErrorFlags::Contains, 2);
	Controller->Possess(Player);
	TestTrue(TEXT("Failed player activation clears all initial grants"), ASC->GetActivatableAbilities().IsEmpty());

	Enemy->AnomalyDefinition = NewObject<UUWAnomalyDefinition>(Enemy);
	auto& Setup = Enemy->AnomalyDefinition->AnomalySetup;
	auto& EnemyRow = Setup.InitialAbilities.AddDefaulted_GetRef();
	EnemyRow.Ability = FeedingClass;
	EnemyRow.bActivateOnSpawn = true;
	Setup.InitialEffects.AddDefaulted_GetRef().Effect = UUWTestAnomalyEffect::StaticClass();
	Enemy->FinishSpawning(FTransform::Identity);
	TestTrue(TEXT("Failed anomaly activation clears grants, effects and conflict readiness"),
		Enemy->Abilities->GetActivatableAbilities().IsEmpty() && Enemy->Abilities->GetActiveEffects(FGameplayEffectQuery()).IsEmpty()
		&& !Enemy->AnomalyComponent->CanParticipateInConflict() && !Enemy->AnomalyComponent->IsAnomalyReady());
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
