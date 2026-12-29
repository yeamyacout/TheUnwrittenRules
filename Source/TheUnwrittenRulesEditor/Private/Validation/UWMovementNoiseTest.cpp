#if WITH_DEV_AUTOMATION_TESTS

#include "../InvestigatorPoseSearch.h"
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "Sound/SoundBase.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "AssetCompilingManager.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Player/Data/UWInvestigatorDefinition.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Player/UWInvestigatorFootsteps.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWMovementNoiseTest, "TheUnwrittenRules.Player.MovementNoise",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 在临时世界检验通知、听觉、第一人称落脚、翻越和重落地事件。
bool FUWMovementNoiseTest::RunTest(const FString& Parameters)
{
	namespace Noise = UWGameplayTags::Noise::Movement;
	auto* Class = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	FTestWorldWrapper Test;
	if (!Class || !Test.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("Missing player Blueprint or test world"));
		return false;
	}
	auto* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}

	// 仅在临时世界中建立地面和翻越用的低栏。
	auto Box = [World](FVector Centre, FVector Extent)
	{
		auto* Owner = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Owner);
		Owner->SetRootComponent(Shape);
		Shape->InitBoxExtent(Extent);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->SetWorldLocation(Centre);
		Shape->RegisterComponent();
		return Owner;
	};
	auto* Ground = Box(FVector(0, 0, -10), FVector(3000, 3000, 10));
	auto* Ear = NewObject<UAIPerceptionComponent>(Ground);
	auto* Hearing = NewObject<UAISenseConfig_Hearing>(Ear);
	Hearing->HearingRange = 4000.f;
	Hearing->DetectionByAffiliation.bDetectEnemies = true;
	Hearing->DetectionByAffiliation.bDetectFriendlies = true;
	Hearing->DetectionByAffiliation.bDetectNeutrals = true;
	Ear->ConfigureSense(*Hearing);
	Ear->RegisterComponent();

	auto* Player = World->SpawnActor<AUWInvestigatorCharacter>(Class, FVector(0, 0, 92), FRotator::ZeroRotator);
	auto* Controller = World->SpawnActor<APlayerController>();
	if (!Player || !Controller || !Player->InvestigatorDefinition)
	{
		AddError(TEXT("Player needs an assigned definition and a controller"));
		return false;
	}
	// 临时世界不创建 ULocalPlayer，显式声明本地控制才能推进移动和重力。
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Player);
	// 同步测试会在编辑器异步索引完成前结束，先等待实际使用的动画库，运行时仍异步。
	const auto* Anim = Cast<UUWInvestigatorAnimInstance>(Player->GetMesh()->GetAnimInstance());
	const UChooserTable* Table = Anim ? Anim->MotionChooser.LoadSynchronous() : nullptr;
	if (!TestNotNull(TEXT("Animation database chooser"), Table))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	for (const auto& Group : UW::Animation::Groups)
	{
		TArray<TObjectPtr<UPoseSearchDatabase>> Selection;
		if (!TestTrue(Group.Name, Group.Query().Choose(Table, Selection) && Selection.Num() == 1
			&& UW::Animation::VerifyIndex(Selection[0])))
		{
			return false;
		}
	}
	TestTrue(TEXT("Body has toe and ankle bones on both feet"),
		Player->GetMesh()->GetBoneIndex(TEXT("ball_l")) != INDEX_NONE && Player->GetMesh()->GetBoneIndex(TEXT("ball_r")) != INDEX_NONE
		&& Player->GetMesh()->GetBoneIndex(TEXT("foot_l")) != INDEX_NONE && Player->GetMesh()->GetBoneIndex(TEXT("foot_r")) != INDEX_NONE);
	// 离屏世界也实际求值玩家看到的复制姿势，避免只测到隐藏的世界网格。
	auto* View = Player->GetFirstPersonMesh();
	View->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	const auto HearingID = UAISense::GetSenseID<UAISense_Hearing>();

	// 每帧读出听者实际收到的事件并清空记忆，以便统计新脚步。
	TArray<FAIStimulus> Events;
	TArray<double> StepTimes;
	TArray<FVector, TInlineAllocator<8>> ViewFeet;
	double MinFoot = 0., MaxFoot = 0.;
	// 在离线音频设备上核对真实播放请求与第一人称同侧脚接触的帧。
	const bool bAudioTest = FParse::Param(FCommandLine::Get(), TEXT("DeterministicAudio"));
	FAudioDevice* Device = World->GetAudioDeviceRaw();
	if (bAudioTest && (!Device || !Device->IsNonRealtime() || !IsInAudioThread()))
	{
		AddError(TEXT("An offline mixer on the game thread is required for the audio timing check"));
		return false;
	}
	if (bAudioTest)
	{
		World->bAllowAudioPlayback = true;
	}
	TSet<uint32> Played;
	FVector Direction = FVector::ForwardVector;
	auto Advance = [&](int32 Frames, bool bMove = false, int32 FPS = 60)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			if (bMove)
			{
				Player->AddMovementInput(Direction, 1.f, true);
			}
			Test.TickTestWorld(1.f / FPS);
			if (bAudioTest)
			{
				for (const FActiveSound* Active : Device->GetActiveSounds())
				{
					if (Played.Contains(Active->GetPlayOrder()) || !Active->GetSound())
					{
						continue;
					}
					const auto* Data = Player->InvestigatorDefinition.Get();
					if (!Data->WalkSound.Sounds.Contains(Active->GetSound()) && !Data->SprintSound.Sounds.Contains(Active->GetSound()))
					{
						continue;
					}
					Played.Add(Active->GetPlayOrder());
					bool bContact = false;
					for (const auto& Ref : Anim->NotifyQueue.AnimNotifies)
					{
						const auto* Event = Ref.GetNotify();
						const auto* Step = Event ? Cast<UUWAnimNotify_InvestigatorFootstep>(Event->Notify.Get()) : nullptr;
						if (Step)
						{
							const double Toe = View->GetSocketLocation(Step->bRightFoot ? TEXT("ball_r") : TEXT("ball_l")).Z;
							const double Ankle = View->GetSocketLocation(Step->bRightFoot ? TEXT("foot_r") : TEXT("foot_l")).Z;
							bContact |= Toe < 12. && Ankle < 14.;
							UE_LOG(LogTemp, Verbose, TEXT("STEP_AUDIO %.5f %d %s %.2f %.2f"), World->GetTimeSeconds(), Step->bRightFoot, *Active->GetSound()->GetName(), Toe, Ankle);
						}
					}
					TestTrue(TEXT("Audio playback begins on a notified, planted first-person foot"), bContact);
				}
			}

			if (bMove)
			{
				// 听觉事件可能下一帧送达，保留当前帧和前一帧的脚踝及脚掌位置。
				if (ViewFeet.Num() == 8)
				{
					ViewFeet.RemoveAt(0, 4);
				}
				for (const FName Bone : {FName(TEXT("foot_l")), FName(TEXT("foot_r")), FName(TEXT("ball_l")), FName(TEXT("ball_r"))})
				{
					ViewFeet.Add(View->GetSocketLocation(Bone));
				}
				for (const FName Bone : {FName(TEXT("ball_l")), FName(TEXT("ball_r"))})
				{
					const double Height = Player->GetMesh()->GetSocketLocation(Bone).Z;
					MinFoot = FMath::Min(MinFoot, Height);
					MaxFoot = FMath::Max(MaxFoot, Height);
				}
			}
			if (const auto* Info = Ear->GetActorInfo(*Player))
			{
				if (Info->LastSensedStimuli.IsValidIndex(HearingID))
				{
					const auto& Stimulus = Events.Add_GetRef(Info->LastSensedStimuli[HearingID]);
					if (bMove)
					{
						StepTimes.Add(World->GetTimeSeconds());
						const FVector Point = Stimulus.StimulusLocation;
						const bool bViewContact = ViewFeet.ContainsByPredicate([Point](const FVector& Foot)
						{
							return FMath::Abs(Foot.Z) < 12. && FVector::DistSquared2D(Foot, Point) < FMath::Square(5.);
						});
						TestTrue(TEXT("A foot in the first-person pose is planted at the heard contact"), bViewContact);
						TestTrue(TEXT("Footstep is on the floor, not the lifted toe"), FMath::Abs(Stimulus.StimulusLocation.Z) < 1.);
					}
				}
				Ear->ForgetActor(Player);
			}
		}
	};
	Advance(30);
	TestTrue(TEXT("Stationary body and copied view remain silent"), Events.IsEmpty());
	const FVector NearPoint(550, 0, 0);
	UUWNoiseLibrary::ReportGameplayNoise(Player, NearPoint, Noise::Walk, .2f, 600.f);
	Advance(6);
	TestTrue(TEXT("Range unaffected by loudness, source and position stay independent"),
		Events.Num() == 1 && Events[0].Tag == Noise::Walk.GetTag().GetTagName() && FMath::IsNearlyEqual(Events[0].Strength, .2f)
		&& Events[0].StimulusLocation.Equals(NearPoint, 1.0));
	Events.Reset();
	UUWNoiseLibrary::ReportGameplayNoise(Player, FVector(610, 0, 0), Noise::Walk, .2f, 600.f);
	UUWNoiseLibrary::ReportGameplayNoise(Player, NearPoint, Noise::Walk, 0.f, 600.f);
	Advance(6);
	TestTrue(TEXT("Quiet and out-of-range events are ignored"), Events.IsEmpty());

	// 把巡夜人放在旁边，验证输入、动画、下脚、感知和行为决策的整条链路。
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* Observer = WatchmanClass ? World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, FVector(0, 500, 110), FRotator::ZeroRotator) : nullptr;
	auto* Rule = UUWWatchmanComponent::FindWatchman(Observer);
	if (!TestNotNull(TEXT("A Watchman must be listening beside the player"), Rule))
	{
		return false;
	}

	const auto* Definition = Player->InvestigatorDefinition.Get();
	TestTrue(TEXT("Walking sounds softer than sprinting"), Definition->WalkSound.Volume < Definition->SprintSound.Volume);
	TestTrue(TEXT("Both gaits have varied recordings"), Definition->WalkSound.Sounds.Num() > 1 && Definition->SprintSound.Sounds.Num() > 1);

	// 每种步态都使用实际角色、能力、动画和落脚通知。
	auto CheckGait = [&](FGameplayTag Expected, FGameplayTag Button, double StartX, const FUWMovementSound& Sound)
	{
		Player->SetActorLocation(FVector(StartX, 0, 92));
		if (Button.IsValid())
		{
			Player->SetAbilityInput(Button, true);
		}
		Advance(22);
		Events.Reset();
		StepTimes.Reset();
		MinFoot = 1000.;
		MaxFoot = -1000.;
		Advance(78, true);
		if (Expected == Noise::Sprint)
		{
			TestTrue(TEXT("Real sprint footfalls start a warning before a hunt"), Rule->State == EUWWatchmanState::Alert);
		}
		else
		{
			TestTrue(TEXT("Distant walking and close crouching do not break curfew"),
				Rule->State == EUWWatchmanState::Listen || Rule->State == EUWWatchmanState::Patrol);
		}
		Advance(42, true);
		TestTrue(FString::Printf(TEXT("%s uses live Motion Matching"), *Expected.ToString()), Anim->bMatchingActive);
		if (Button.IsValid())
		{
			Player->SetAbilityInput(Button, false);
		}
		Advance(16);
		int32 Hits = 0;
		for (const auto& Event : Events)
		{
			if (Event.Tag == Expected.GetTagName())
			{
				++Hits;
				TestTrue(TEXT("Hearing preserves the configured gait loudness"), FMath::IsNearlyEqual(Event.Strength, Sound.Loudness));
			}
		}
		const double Travel = Player->GetActorLocation().X - StartX;
		AddInfo(FString::Printf(TEXT("%s travel %.1f cm, foot heights %.1f to %.1f cm, heard %d of %d events"),
			*Expected.ToString(), Travel, MinFoot, MaxFoot, Hits, Events.Num()));
		TestTrue(FString::Printf(TEXT("%s travels over 100 cm"), *Expected.ToString()), Travel > 100.);
		// 本项目 GASP 前进步态每两秒约 4 到 5 个走步，脚尖先掠地再着地不应算两步。
		const int32 MaxSteps = Expected == Noise::Sprint ? 8 : 6;
		TestTrue(FString::Printf(TEXT("%s produced %d sensed steps in two seconds"), *Expected.ToString(), Hits), Hits >= (Expected == Noise::Crouch ? 2 : 4) && Hits <= MaxSteps);
	};
	CheckGait(Noise::Walk, FGameplayTag{}, -240, Player->InvestigatorDefinition->WalkSound);
	Observer->SetActorLocation(FVector(0, 175, 110));
	CheckGait(Noise::Crouch, UWGameplayTags::Input::Crouch, -115, Player->InvestigatorDefinition->CrouchSound);
	CheckGait(Noise::Sprint, UWGameplayTags::Input::Sprint, -470, Player->InvestigatorDefinition->SprintSound);
	Player->SetAbilityInput(UWGameplayTags::Input::Sprint, true);
	Advance(78, true);
	Player->SetAbilityInput(UWGameplayTags::Input::Sprint, false);
	TestTrue(TEXT("Further sprint footfalls after grace trigger pursuit"), Rule->State == EUWWatchmanState::Hunt);
	Observer->Destroy();
	Advance(18);

	// 换一个未警告过的巡夜人，让调查员从近旁正常走过，用实际脚步完成警告和追猎。
	Player->SetActorLocation(FVector(-270, 0, 92));
	Observer = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, FVector(0, 175, 110), FRotator::ZeroRotator);
	Rule = UUWWatchmanComponent::FindWatchman(Observer);
	if (!TestNotNull(TEXT("Nearby listener for the walk test"), Rule))
	{
		return false;
	}
	Advance(40);
	Advance(55, true);
	TestTrue(TEXT("A normal close footstep starts a warning, not an immediate kill"),
		Rule->State == EUWWatchmanState::Alert && !Player->IsConsumed());
	Advance(84, true);
	TestTrue(TEXT("More close walking after the grace period triggers pursuit"), Rule->State == EUWWatchmanState::Hunt);
	Observer->Destroy();
	Advance(18);

	// 在不同帧率下测量连续迈步的间隔，漏掉一次着地或摆动腿重复计步都会超出范围。
	for (const int32 FPS : {30, 60, 120})
	{
		for (const bool bSprint : {false, true})
		{
			Player->SetActorLocation(FVector(bSprint ? -465 : -235, 0, 92));
			Advance(90);
			if (bSprint)
			{
				Player->SetAbilityInput(UWGameplayTags::Input::Sprint, true);
			}
			StepTimes.Reset();
			Events.Reset();
			Advance(2 * FPS, true, FPS);
			if (bSprint)
			{
				Player->SetAbilityInput(UWGameplayTags::Input::Sprint, false);
			}
			const FString Gait = FString::Printf(TEXT("%s %d FPS"), bSprint ? TEXT("Sprint") : TEXT("Walk"), FPS);
			double Shortest = 2., Longest = 0.;
			for (int32 Index = 1; Index < StepTimes.Num(); ++Index)
			{
				const double Interval = StepTimes[Index] - StepTimes[Index - 1];
				Shortest = FMath::Min(Shortest, Interval);
				Longest = FMath::Max(Longest, Interval);
			}
			AddInfo(FString::Printf(TEXT("%s: %d steps, spacing %.3f to %.3f s"), *Gait, StepTimes.Num(), Shortest, Longest));
			TestTrue(Gait + TEXT(" no missed or doubled steps"), StepTimes.Num() >= 4 &&
				Shortest > (bSprint ? .20 : .28) && Longest < (bSprint ? .51 : .62));
			Advance(35);
			Events.Reset();
			Advance(15);
			TestTrue(Gait + TEXT(" no steps after stopping"), Events.IsEmpty());
		}
	}

	// 从步行切入冲刺，再快速反向和急停，复现运动匹配中途换片。
	Player->SetActorLocation(FVector(-250, 0, 92));
	Advance(50);
	Events.Reset();
	StepTimes.Reset();
	Advance(52, true);
	Player->SetAbilityInput(UWGameplayTags::Input::Sprint, true);
	Advance(48, true);
	Direction = -FVector::ForwardVector;
	Advance(60, true);
	Player->SetAbilityInput(UWGameplayTags::Input::Sprint, false);
	Advance(42, true);
	Direction = FVector::ForwardVector;
	Advance(48);
	Events.Reset();
	Advance(12);
	TestTrue(TEXT("A quick stop silences both meshes"), Events.IsEmpty());

	Player->SetActorLocation(FVector(0, 0, 92));
	Advance(16);
	Box(FVector(90, 0, 36), FVector(10, 180, 36));
	// 降低临时配置的落地阈值，刻意让翻越结束后的短距离下落也满足落地条件。
	Player->InvestigatorDefinition = DuplicateObject<UUWInvestigatorDefinition>(Player->InvestigatorDefinition, Player);
	Player->InvestigatorDefinition->LandingNoiseSpeed = 1.f;
	Events.Reset();
	Player->SetAbilityInput(UWGameplayTags::Input::Vault, true);
	TestTrue(TEXT("Real vault started"), Player->IsVaulting());
	Advance(120);
	Player->SetAbilityInput(UWGameplayTags::Input::Vault, false);
	TestTrue(TEXT("Vault landing emits only one noise"),
		Events.Num() == 1 && Events[0].Tag == Noise::Vault.GetTag().GetTagName());
	Events.Reset();
	Player->SetActorLocation(FVector(-200, 0, 400));
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	Advance(90);
	TestTrue(TEXT("Player landed on the floor"), Player->GetCharacterMovement()->IsMovingOnGround());
	TestTrue(TEXT("High fall emits one impact"), Events.Num() == 1 && Events[0].Tag == Noise::Landing.GetTag().GetTagName());
	if (bAudioTest)
	{
		AddInfo(FString::Printf(TEXT("Checked %d playbacks against visible foot contact"), Played.Num()));
		TestTrue(TEXT("Offline mixer receives walking and sprinting"), Played.Num() >= 30);
	}
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
