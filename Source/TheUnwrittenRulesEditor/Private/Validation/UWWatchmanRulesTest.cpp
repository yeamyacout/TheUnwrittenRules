#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/Animation/UWWatchmanAnimation.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "Anomalies/Watchman/UWWatchmanEchoZone.h"
#include "AssetCompilingManager.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanRulesTest, "TheUnwrittenRules.Anomalies.Watchman.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 只从听觉入口触发真实的行为树、能力与动画通知，验证追猎和回声弱点。
bool FUWWatchmanRulesTest::RunTest(const FString& Parameters)
{
	using EState = EUWWatchmanState;
	namespace Tags = UWGameplayTags::State::Anomaly::Watchman;
	auto* Class = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* ZoneClass = LoadClass<AUWWatchmanEchoZone>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_WatchmanEchoZone.BP_WatchmanEchoZone_C"));
	auto* SourceClass = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyPawn.BP_AnomalyPawn_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr, TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	FTestWorldWrapper Test;
	if (!Class || !SourceClass || !ZoneClass || !ModeClass || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Watchman fixtures unavailable"));
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	World->GetWorldSettings()->DefaultGameMode = ModeClass;
	World->SpawnActor<APlayerStart>(FVector(0, -500, 100), FRotator::ZeroRotator);
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	// 临时碰撞体只用于模拟地面或封闭门，不修改关卡。
	auto Block = [World](FVector Center, FVector Size)
	{
		auto* Owner = World->SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Owner);
		Owner->SetRootComponent(Box);
		Box->InitBoxExtent(Size);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetWorldLocation(Center);
		Box->RegisterComponent();
		return Owner;
	};
	Block(FVector(0, 0, -10), FVector(5000, 5000, 10));
	// 固定型声源没有自带碰撞体，临时加上与调查员同尺寸的受击胶囊。
	auto Source = [World, SourceClass](FVector Position)
	{
		const FTransform Pose(Position);
		auto* Pawn = World->SpawnActorDeferred<AUWAnomalyPawn>(SourceClass, Pose);
		if (Pawn)
		{
			Pawn->AnomalyDefinition = NewObject<UUWAnomalyDefinition>(Pawn);
			Pawn->FinishSpawning(Pose);
			auto* Capsule = NewObject<UCapsuleComponent>(Pawn);
			Capsule->SetupAttachment(Pawn->GetRootComponent());
			Capsule->InitCapsuleSize(34.f, 90.f);
			Capsule->SetCollisionProfileName(TEXT("Pawn"));
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Capsule->RegisterComponent();
		}
		return Pawn;
	};
	auto* A = Source(FVector(500, 0, 90));
	auto* B = Source(FVector(0, 700, 90));
	auto* Body = World->SpawnActor<AUWAnomalyCharacter>(Class, FVector(0, 0, 110), FRotator::ZeroRotator);
	auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
	auto* AI = Body ? Cast<AAIController>(Body->GetController()) : nullptr;
	auto* BB = AI ? AI->GetBlackboardComponent() : nullptr;
	auto* DA = Body ? Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition) : nullptr;
	if (!A || !B || !BB || !DA || !Rule || !Body->AnomalyComponent->IsAnomalyReady()
		|| !DA->WarningMontage || !DA->ExecutionMontage || !Body->GetMesh()->GetSkeletalMeshAsset())
	{
		AddError(TEXT("BP_Watchman must start with a valid tree, data asset and animations"));
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	// 使用固定时间步进，确保蒙太奇、通知和计时器一起执行。
	auto Step = [&Test](float Seconds)
	{
		const int32 Count = FMath::RoundToInt(Seconds * 60.f);
		for (int32 I = 0; I < Count; ++I)
		{
			Test.TickTestWorld(1.f / 60.f);
		}
	};
	// 通过真实的感知系统投递事件，不直接调用巡夜人规则。
	auto Sound = [](AActor* Sender, float Strength = 1.f)
	{
		UUWNoiseLibrary::ReportGameplayNoise(Sender, Sender->GetActorLocation(),
			UWGameplayTags::Noise::Movement::Sprint, Strength, 3500.f);
	};
	Step(.25f);
	auto* Mesh = Body->GetMesh();
	auto* Stick = Cast<UStaticMeshComponent>(Body->FindComponentByTag(UStaticMeshComponent::StaticClass(), TEXT("WatchmanBaton")));
	auto* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	TestTrue(TEXT("Custom body, movement and both montages share Manny's skeleton"),
		Manny && Mesh->GetSkeletalMeshAsset() != Manny && Mesh->GetSkeletalMeshAsset()->GetSkeleton() == Manny->GetSkeleton()
		&& DA->WarningMontage->GetSkeleton() == Manny->GetSkeleton() && DA->ExecutionMontage->GetSkeleton() == Manny->GetSkeleton()
		&& Cast<UUWWatchmanAnimInstance>(Mesh->GetAnimInstance()));
	TestTrue(TEXT("Baton is an editable independent hand attachment"),
		Stick && Stick->GetStaticMesh() && Stick->GetAttachParent() == Mesh && Stick->GetAttachSocketName() == TEXT("hand_r"));
	if (Stick)
	{
		const FVector Tip = Stick->GetComponentTransform().TransformPosition(FVector(0, 0, 43.9f));
		const FVector LocalTip = Mesh->GetComponentTransform().InverseTransformPosition(Tip);
		AddInfo(FString::Printf(TEXT("Baton tip in mesh space %s"), *LocalTip.ToString()));
		TestTrue(TEXT("Idle baton points down and clears the right knee"), LocalTip.X < -18. && LocalTip.Z < 75.);
	}
	TestTrue(TEXT("Without a route the Watchman stops to listen"), Rule->State == EState::Listen);
	Sound(Body);
	Sound(A, .1f);
	Step(.2f);
	TestFalse(TEXT("No warning from self or faint steps"), BB->GetValueAsBool(TEXT("Acting")) || BB->GetValueAsObject(TEXT("Target")));
	// 静听时应能分辨 31 米外的冲刺，声源本身仍受 32 米的上限约束。
	A->SetActorLocation(FVector(3100, 0, 90));
	UUWNoiseLibrary::ReportGameplayNoise(A, A->GetActorLocation(), UWGameplayTags::Noise::Movement::Sprint, .8f, 3200.f);
	Step(.17f);
	TestTrue(TEXT("First violation starts the warning montage without a kill"),
		Rule->State == EState::Alert && Body->Abilities->HasMatchingGameplayTag(Tags::Warning)
		&& Mesh->GetAnimInstance() && Mesh->GetAnimInstance()->Montage_IsPlaying(DA->WarningMontage));
	A->SetActorLocation(FVector(500, 0, 90));
	const auto Original = A->GetActorLocation();
	Sound(A);
	Step(.5f);
	Sound(A);
	Step(DA->WarningGrace + .15f);
	TestTrue(TEXT("A burst and a sound during grace cannot mark the source"),
		Rule->State == EState::Alert && !BB->GetValueAsBool(TEXT("NeedsWarning")) && !BB->GetValueAsBool(TEXT("Acting")));
	Sound(B);
	Step(.2f);
	TestTrue(TEXT("Another source receives a separate first warning"),
		Rule->State == EState::Alert && BB->GetValueAsObject(TEXT("Target")) == B && Body->Abilities->HasMatchingGameplayTag(Tags::Warning));
	Step(DA->WarningMontage->GetPlayLength());
	Sound(A);
	Step(.2f);
	TestTrue(TEXT("Only the doubly offending source is hunted"), Rule->State == EState::Hunt && BB->GetValueAsObject(TEXT("Target")) == A);
	A->SetActorLocation(FVector(-600, 300, 90));
	Step(.4f);
	TestTrue(TEXT("Silent movement at distance does not reveal the new location"), BB->GetValueAsVector(TEXT("LastHeardLocation")).Equals(Original, 1.));
	// 两个有标记的远方目标以新声为先，能听见的近身呼吸优先于远处的旧声。
	Sound(B);
	Step(.2f);
	TestTrue(TEXT("A fresh marked source can draw the hunt away from an old remote trail"),
		Rule->State == EState::Hunt && BB->GetValueAsObject(TEXT("Target")) == B);

	// 暂停行为树后静默接近，只有恢复服务后才应切换目标。
	auto* Brain = AI->GetBrainComponent();
	if (!TestNotNull(TEXT("Watchman has a brain to pause"), Brain))
	{
		return false;
	}
	Brain->PauseLogic(TEXT("Verify Watchman memory service pause"));
	A->SetActorLocation(Body->GetActorLocation() + FVector(260, 0, 0));
	Step(.25f);
	TestTrue(TEXT("Paused tree keeps the previous target while another approaches silently"),
		Brain->IsPaused() && BB->GetValueAsObject(TEXT("Target")) == B);
	Brain->ResumeLogic(TEXT("Resume Watchman memory service"));
	Step(.2f);
	TestTrue(TEXT("Unobstructed breathing takes precedence over a distant noise"),
		BB->GetValueAsObject(TEXT("Target")) == A && BB->GetValueAsVector(TEXT("LastHeardLocation")).Equals(A->GetActorLocation(), 1.));

	// A 引发攻击后绕到身后，未标记的 C 先接触警棍，已标记的 B 在同一挥棍区间随后进入。
	const FVector Near = Body->GetActorLocation() + FVector(DA->SwingRadius - 5.f, 0, 0);
	auto* C = Source(FVector(0, -700, 90));
	if (!TestNotNull(TEXT("Unmarked bystander"), C))
	{
		return false;
	}
	A->SetActorLocation(Near);
	Step(.15f);
	TestTrue(TEXT("The swing starts against A"), Rule->State == EState::Execute && BB->GetValueAsObject(TEXT("Target")) == A);
	A->SetActorLocation(Body->GetActorLocation() - FVector(DA->SwingRadius + 10.f, 0, 0));
	C->SetActorLocation(Near + FVector(-10, 28, 0));
	const auto ImpactTag = UWGameplayTags::Event::Watchman::BatonImpact.GetTag();
	TArray<AActor*> Contacts;
	// 从真实 GAS 事件收集接触对象，检查同一棍的跨帧去重和后续命中。
	const auto Observer = Body->Abilities->GenericGameplayEventCallbacks.FindOrAdd(ImpactTag).AddLambda(
		[&Contacts](const FGameplayEventData* Event)
		{
			Contacts.Append(UAbilitySystemBlueprintLibrary::GetActorsFromTargetData(Event->TargetData, 0));
		});
	const int32 SwingFrames = FMath::CeilToInt(60.f * DA->ExecutionMontage->GetPlayLength() / DA->ExecutionMontage->RateScale);
	for (int32 Frame = 0; Frame < SwingFrames && Rule->State == EState::Execute && Contacts.IsEmpty(); ++Frame)
	{
		Test.TickTestWorld(1.f / 60.f);
	}
	TestTrue(TEXT("The unmarked bystander was physically hit first"), Contacts.Num() == 1 && Contacts[0] == C);
	B->SetActorLocation(Near);
	for (int32 Frame = 0; Frame < SwingFrames && Rule->State == EState::Execute; ++Frame)
	{
		Test.TickTestWorld(1.f / 60.f);
	}
	Body->Abilities->GenericGameplayEventCallbacks.FindChecked(ImpactTag).Remove(Observer);
	TestTrue(TEXT("One swing reports each contact once without hitting the original target behind the Watchman"),
		Contacts.Num() == 2 && Contacts[1] == B && !A->AnomalyComponent->IsAnomalyDead());
	TestFalse(TEXT("Physical contact alone cannot kill an unmarked source"), C->AnomalyComponent->IsAnomalyDead());
	TestTrue(TEXT("B is resolved by its own mark and level, and the missed A stays hunted"),
		B->AnomalyComponent->IsAnomalyDead() == (Body->AnomalyComponent->GetAnomalyLevel() > B->AnomalyComponent->GetAnomalyLevel())
		&& BB->GetValueAsObject(TEXT("Target")) == A && Rule->State == EState::Hunt);
	B->SetActorLocation(FVector(0, -700, 90));
	C->SetActorLocation(FVector(0, 700, 90));
	A->SetActorLocation(FVector(-600, 300, 90));
	Step(DA->LoseTrailAfter + .35f);
	TestTrue(TEXT("Silence clears the old trail"), !BB->GetValueAsObject(TEXT("Target")) && !BB->IsVectorValueSet(TEXT("LastHeardLocation")));
	// 检查真实调查员在开门、闪避、命中三个阶段的生死结果。
	auto* PC = World->SpawnActor<APlayerController>();
	auto* Mode = World->GetAuthGameMode<AUWGameMode>();
	if (!PC || !Mode)
	{
		AddError(TEXT("Missing investigator controller or game mode"));
		return false;
	}
	PC->SetAsLocalPlayerController();
	Mode->RestartPlayer(PC);
	auto* Player = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
	if (!TestNotNull(TEXT("Investigator"), Player))
	{
		return false;
	}
	Step(.25f);
	Sound(Player);
	Step(DA->WarningGrace + DA->WarningMontage->GetPlayLength());
	Sound(Player);
	Step(.2f);
	const FVector Door = (Body->GetActorLocation() + Near) * .5;
	auto* Wall = Block(Door, FVector(4, 220, 170));
	Player->SetActorLocation(Near);
	Step(.35f);
	TestTrue(TEXT("A closed door prevents execution"), Rule->State == EState::Hunt && !Player->IsConsumed());
	Wall->Destroy();
	Step(.22f);
	TestTrue(TEXT("Opening the door starts the real execution ability"),
		Rule->State == EState::Execute && Body->Abilities->HasMatchingGameplayTag(Tags::Executing) && !Player->IsConsumed());
	Player->SetActorLocation(FVector(600, 0, 100));
	Step(DA->ExecutionMontage->GetPlayLength());
	TestTrue(TEXT("Leaving before impact evades the strike"), !Player->IsConsumed() && Rule->State == EState::Hunt);
	Player->SetActorLocation(Near);
	Step(.18f);
	TestTrue(TEXT("The next swing starts without an immediate hit"), Rule->State == EState::Execute && !Player->IsConsumed());
	Wall = Block(Door, FVector(4, 220, 170));
	Step(DA->ExecutionMontage->GetPlayLength());
	TestTrue(TEXT("Closing a door during a swing prevents the impact"), !Player->IsConsumed() && Rule->State == EState::Hunt);
	Wall->Destroy();
	Step(.45f);
	TestTrue(TEXT("A clear target is killed at the accelerated impact within 450 ms including acquisition"), Player->IsConsumed());
	Step(2.5f);
	TestTrue(TEXT("A new investigator starts free of the previous mark"),
		IsValid(PC->GetPawn()) && PC->GetPawn() != Player && BB->GetValueAsObject(TEXT("Target")) == nullptr);
	// 站在同一区域等警戒结束仍保留回声，但离开就清零。
	auto* Zone = World->SpawnActor<AUWWatchmanEchoZone>(ZoneClass, Body->GetActorLocation(), FRotator::ZeroRotator);
	Step(.1f);
	if (!Zone || !Body->IsOverlappingActor(Zone))
	{
		AddError(TEXT("Watchman must overlap BP_WatchmanEchoZone"));
		return false;
	}
	Sound(A);
	Step(.25f);
	TestEqual(TEXT("No echo before the notify"), Rule->EchoCount, 0);
	Step(DA->WarningMontage->GetPlayLength() + DA->EchoDelay);
	TestEqual(TEXT("One genuine warning produces one echo"), Rule->EchoCount, 1);
	Zone->SetActorLocation(FVector(4000, 0, 0));
	Step(.1f);
	TestEqual(TEXT("Leaving clears the previous echo"), Rule->EchoCount, 0);
	Zone->SetActorLocation(Body->GetActorLocation());
	Sound(C);
	Step(DA->WarningWindow + DA->WarningMontage->GetPlayLength() + .5f);
	TestTrue(TEXT("A single echo survives expiration of all warnings"), Rule->EchoCount == 1 && !BB->GetValueAsObject(TEXT("Target")));
	Sound(C);
	Step(DA->WarningMontage->GetPlayLength() + DA->EchoDelay);
	TestTrue(TEXT("Second echo causes permanent death"), Rule->bPermanentlyDead && Body->AnomalyComponent->IsAnomalyDead());
	Sound(A);
	Step(DA->RevivalDelay + .5f);
	TestTrue(TEXT("External sound cannot recall a permanent death"), Rule->bPermanentlyDead && !Rule->bReviving && (!Stick || !Stick->IsVisible()));
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
