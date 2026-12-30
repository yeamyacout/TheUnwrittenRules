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
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Combat/UWAnimNotifyState_MeleeTrace.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanRulesTest, "TheUnwrittenRules.Anomalies.Watchman.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 用听觉和真实身体接触触发行为树、能力与动画通知，验证挥棍和回声弱点。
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
	// 用当前静听半径和声源传播上限的较小值，检查边界内外的听觉反应。
	constexpr float SprintRange = 3200.f;
	const float AudibleRange = FMath::Min(DA->ListeningRadius, SprintRange);
	AddInfo(FString::Printf(TEXT("Watchman radii: patrol %.0f, listen %.0f, audible sprint %.0f cm"),
		DA->HearingRadius, DA->ListeningRadius, AudibleRange));
	// 在给定距离发送一次相同强度的冲刺声。
	auto SprintAt = [&](float Range)
	{
		A->SetActorLocation(Body->GetActorLocation() + FVector(Range, 0, 0));
		UUWNoiseLibrary::ReportGameplayNoise(A, A->GetActorLocation(), UWGameplayTags::Noise::Movement::Sprint, .8f, SprintRange);
		Step(.17f);
	};
	SprintAt(AudibleRange + 100.f);
	TestTrue(TEXT("A sprint outside the configured audible range is ignored"),
		Rule->State == EState::Listen && !BB->GetValueAsObject(TEXT("Target")));
	SprintAt(AudibleRange - 100.f);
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
	const auto CollectContacts = [&Contacts](const FGameplayEventData* Event)
	{
		Contacts.Append(UAbilitySystemBlueprintLibrary::GetActorsFromTargetData(Event->TargetData, 0));
	};
	const auto Observer = Body->Abilities->GenericGameplayEventCallbacks.FindOrAdd(ImpactTag).AddLambda(CollectContacts);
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
	// 只采样蒙太奇定义的攻击区间，忽略收棍和待机时的低点。
	const auto* Window = DA->ExecutionMontage->Notifies.FindByPredicate([](const FAnimNotifyEvent& Event)
	{
		return Event.NotifyStateClass && Event.NotifyStateClass->IsA<UUWAnimNotifyState_MeleeTrace>();
	});
	if (!TestNotNull(TEXT("Baton attack window"), Window)) return false;
	// 记录真正的挥棍和轨迹命中，避免用处决结果掩盖动画没打中或重复命中的问题。
	auto CheckStrike = [&](AUWInvestigatorCharacter* Victim, const FString& Posture)
	{
		Contacts.Reset();
		const auto HitObserver = Body->Abilities->GenericGameplayEventCallbacks.FindOrAdd(ImpactTag).AddLambda(CollectContacts);
		const double Distance = FVector::Dist2D(Body->GetActorLocation(), Victim->GetActorLocation());
		const double Top = Victim->GetActorLocation().Z + Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		bool bSwing = false;
		double LowestTip = TNumericLimits<double>::Max();
		for (int32 Frame = 0; Frame < 27; ++Frame)
		{
			Test.TickTestWorld(1.f / 60.f);
			if (Rule->State == EState::Execute && Mesh->GetAnimInstance()->Montage_IsPlaying(DA->ExecutionMontage))
			{
				bSwing = true;
				const float Position = Mesh->GetAnimInstance()->Montage_GetPosition(DA->ExecutionMontage);
				if (Stick && Position >= Window->GetTriggerTime() && Position <= Window->GetEndTriggerTime())
				{
					LowestTip = FMath::Min(LowestTip, Stick->GetSocketLocation(TEXT("BatonTip")).Z);
				}
			}
		}
		Body->Abilities->GenericGameplayEventCallbacks.FindChecked(ImpactTag).Remove(HitObserver);
		AddInfo(FString::Printf(TEXT("%s at %.0f cm, capsule top %.0f, lowest active tip %.0f, contacts %d"),
			*Posture, Distance, Top, LowestTip, Contacts.Num()));
		TestTrue(Posture + TEXT(" is within the visible descending arc"), LowestTip <= Top);
		TestTrue(Posture + TEXT(" triggers the actual execution montage"), bSwing);
		TestTrue(Posture + TEXT(" receives exactly one traced baton hit"), Contacts.Num() == 1 && Contacts[0] == Victim);
		TestTrue(Posture + TEXT(" is killed within 450 ms including acquisition"), Victim->IsConsumed());
		Step(2.5f);
		TestTrue(TEXT("A new investigator starts free of the previous mark"),
			IsValid(PC->GetPawn()) && PC->GetPawn() != Victim && BB->GetValueAsObject(TEXT("Target")) == nullptr);
	};
	Wall->Destroy();
	CheckStrike(Player, TEXT("Standing investigator"));

	// 先让新调查员违规，再用真实蹲伏输入压低胶囊。移动到近身和起手边缘时保持双脚落地。
	for (const float Range : { 85.f, DA->SwingRadius - 2.f })
	{
		auto* Low = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
		if (!TestNotNull(TEXT("Respawned investigator"), Low)) return false;
		Sound(Low);
		Step(DA->WarningGrace + DA->WarningMontage->GetPlayLength());
		Sound(Low);
		Step(.2f);
		const float StandingHalfHeight = Low->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Low->SetAbilityInput(UWGameplayTags::Input::Crouch, true);
		Step(.3f);
		TestTrue(TEXT("The live marked investigator actually crouches outside melee range"),
			Low->bIsCrouched && Low->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() < StandingHalfHeight
			&& Rule->State == EState::Hunt && BB->GetValueAsObject(TEXT("Target")) == Low);
		const FVector Base = Body->GetActorLocation();
		Low->SetActorLocation(FVector(Base.X + Range, Base.Y, Low->GetActorLocation().Z));
		CheckStrike(Low, TEXT("Crouching investigator"));
	}
	// 从侧面用调查员胶囊真实扫到巡夜人，靠近但没有阻挡碰撞时不得出棍。
	auto TouchBody = [&](AUWInvestigatorCharacter* Visitor)
	{
		FVector Center = Body->GetActorLocation();
		Center.Z = Visitor->GetActorLocation().Z;
		const double Radius = Body->GetCapsuleComponent()->GetScaledCapsuleRadius()
			+ Visitor->GetCapsuleComponent()->GetScaledCapsuleRadius();
		Visitor->SetActorLocation(Center + FVector(0, Radius + 12., 0));
		Step(.05f);
		TestFalse(TEXT("A gap between the capsules is not contact"), Rule->State == EState::Execute);
		FHitResult Contact;
		Visitor->SetActorLocation(Center, true, &Contact);
		return Contact.bBlockingHit && Contact.GetActor() == Body;
	};
	TestFalse(TEXT("The Watchman does not add a character push force"), Body->GetCharacterMovement()->bEnablePhysicsInteraction);
	auto* Visitor = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
	if (!Visitor || !TestTrue(TEXT("Swept capsule touches the Watchman"), TouchBody(Visitor))) return false;
	Step(.12f);
	TestTrue(TEXT("Touch starts a real swing immediately without warning or instant damage"),
		Rule->State == EState::Execute && Body->Abilities->HasMatchingGameplayTag(Tags::Executing)
		&& BB->GetValueAsObject(TEXT("Target")) == Visitor && !BB->GetValueAsBool(TEXT("NeedsWarning"))
		&& !Visitor->IsConsumed());
	Visitor->SetActorLocation(FVector(600, 0, 100));
	Step(DA->ExecutionMontage->GetPlayLength() + .25f);
	TestTrue(TEXT("Dodging a contact swing leaves no artificial hunt or warning"),
		!Visitor->IsConsumed() && !BB->GetValueAsObject(TEXT("Target")) && Rule->State != EState::Hunt);
	Visitor->SetAbilityInput(UWGameplayTags::Input::Crouch, true);
	Step(.25f);
	if (!TestTrue(TEXT("A silent crouching player touches the Watchman"), Visitor->bIsCrouched && TouchBody(Visitor))) return false;
	CheckStrike(Visitor, TEXT("Crouched contact"));

	// 敲棍过程中发生接触应取消警告并立即改用处决能力。
	Visitor = Cast<AUWInvestigatorCharacter>(PC->GetPawn());
	if (!TestNotNull(TEXT("Fresh investigator for warning interruption"), Visitor)) return false;
	Sound(Visitor);
	Step(.12f);
	TestTrue(TEXT("Warning is active before contact"), Rule->State == EState::Alert && BB->GetValueAsBool(TEXT("Acting")));
	if (!TestTrue(TEXT("Contact during warning"), TouchBody(Visitor))) return false;
	CheckStrike(Visitor, TEXT("Contact interrupts warning"));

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
