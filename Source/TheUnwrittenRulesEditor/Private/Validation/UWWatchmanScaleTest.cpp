#if WITH_DEV_AUTOMATION_TESTS

#include "UWWatchmanNavigation.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "AssetCompilingManager.h"
#include "BrainComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Framework/UWGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Gameplay/Patrol/UWPatrolRoute.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWWatchmanScaleTest, "TheUnwrittenRules.Performance.WatchmanScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)

// 按数量、视点和门状态分别测量独立世界，排除载入、建图、预热和统计本身的时间。
bool FUWWatchmanScaleTest::RunTest(const FString& Parameters)
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Param(Cmd, TEXT("UWWatchmanScale")))
	{
		AddInfo(TEXT("Scale benchmark skipped. Opt in with -UWWatchmanScale [-UWScaleRepeats=3] [-UWScaleFrames=240]."));
		return true;
	}
	int32 Repeats = 1;
	int32 Frames = 240;
	FParse::Value(Cmd, TEXT("UWScaleRepeats="), Repeats);
	FParse::Value(Cmd, TEXT("UWScaleFrames="), Frames);
	Repeats = FMath::Clamp(Repeats, 1, 5);
	Frames = FMath::Clamp(Frames, 120, 360);
	constexpr float Delta = 1.f / 60.f;
	auto* RouteClass = LoadClass<AUWPatrolRoute>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_PatrolRoute.BP_PatrolRoute_C"));
	auto* WatchmanClass = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Watchman/Blueprints/BP_Watchman.BP_Watchman_C"));
	auto* DoorClass = LoadClass<AUWDoor>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_Door.BP_Door_C"));
	auto* ModeClass = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!RouteClass || !WatchmanClass || !DoorClass || !ModeClass)
	{
		AddError(TEXT("Missing Watchman scale benchmark Blueprints"));
		return false;
	}
	AddInfo(TEXT("World::Tick wall time only, fixed 60 Hz simulation. NullRHI does not measure GPU, display FPS or real visibility."));
	for (int32 Run = 1; Run <= Repeats; ++Run)
	for (int32 Count : {1, 10, 30, 50})
	for (const FString& Scene : {FString(TEXT("Near")), FString(TEXT("Far")), FString(TEXT("Locked"))})
	{
		const bool bFar = Scene == TEXT("Far");
		const bool bLocked = Scene == TEXT("Locked");
		FTestWorldWrapper Test;
		if (!Test.CreateTestWorld(EWorldType::Game)) return false;
		auto* World = Test.GetTestWorld();
		if (!World->GetAISystem()) World->CreateAISystem();
		AUWDoor* Door = bLocked ? World->SpawnActor<AUWDoor>(DoorClass, FVector(-11, 365, 0), FRotator(0, 90, 0)) : nullptr;
		if (bLocked && !TestNotNull(TEXT("Door on the patrol route"), Door)) return false;
		if (!BuildWatchmanNavigation(*this, World, bLocked)) return false;

		// 十条平行路线绕开中央墙体，受阻组则从相同阵列向同一个上锁的门洞聚集。
		TArray<AUWAnomalyCharacter*> Bodies;
		for (int32 I = 0; I < Count; ++I)
		{
			constexpr double Lanes[] = {430., 320., 540., 650., 760.};
			const double Lane = Lanes[I % 5];
			const double Y = (I % 10 < 5) ? Lane : -Lane;
			const FVector Start(-460. - 120. * (I / 10), Y, 115.);
			const FVector Goal(860., bLocked ? 430. : Y, 0.);
			auto* Route = World->SpawnActor<AUWPatrolRoute>(RouteClass, Goal, FRotator::ZeroRotator);
			auto* Body = World->SpawnActor<AUWAnomalyCharacter>(WatchmanClass, Start, FRotator::ZeroRotator);
			auto* Rule = UUWWatchmanComponent::FindWatchman(Body);
			if (!Route || !Route->Route || !Rule)
			{
				AddError(TEXT("Could not populate the Watchman scale scene"));
				return false;
			}
			Route->Route->SetSplinePoints({FVector::ZeroVector, FVector(-1560., 0., 0.)}, ESplineCoordinateSpace::Local);
			Rule->PatrolRoute = Route;
			Bodies.Add(Body);
		}
		World->GetWorldSettings()->DefaultGameMode = ModeClass;
		World->SpawnActor<APlayerStart>(FVector(840, -580, 100), FRotator::ZeroRotator);
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (!Test.BeginPlayInTestWorld())
		{
			Test.ForwardErrorMessages(this);
			return false;
		}
		if (Door) Door->SetLocked(true);

		// 使用固定的本地视点，避免调查员动画、重力和脚步声改变本次巡逻负载。
		auto* PC = World->SpawnActor<APlayerController>();
		auto* Observer = World->SpawnActor<APawn>();
		if (!PC || !Observer) return false;
		if (!Observer->GetRootComponent())
		{
			auto* Anchor = NewObject<USceneComponent>(Observer);
			Observer->SetRootComponent(Anchor);
			Anchor->RegisterComponent();
		}
		const FVector Camera(bFar ? 8200. : 780., 0., 160.);
		const FRotator Facing(0., bFar ? 0. : 180., 0.);
		Observer->SetActorLocationAndRotation(Camera, Facing);
		PC->SetAsLocalPlayerController();
		PC->Possess(Observer);
		PC->SetControlRotation(Facing);
		PC->SetViewTarget(Observer);
		for (int32 I = 0; I < 60; ++I) Test.TickTestWorld(Delta);
		FVector Eye;
		FRotator Rotation;
		PC->GetPlayerViewPoint(Eye, Rotation);
		if (!TestTrue(TEXT("Scale view is active"), World->GetFirstPlayerController() == PC
			&& FVector::Dist2D(Eye, Camera) < 1. && Rotation.Vector().Dot(Facing.Vector()) > .99)) return false;

		TArray<FVector> Positions;
		TArray<uint32> Revisions;
		for (auto* Body : Bodies)
		{
			auto* AI = Cast<AUWWatchmanAIController>(Body->GetController());
			if (!AI || !AI->GetBrainComponent() || !AI->GetBrainComponent()->IsRunning()
				|| !Body->AnomalyComponent->IsAnomalyReady() || !Body->GetMesh()->GetAnimInstance())
			{
				AddError(TEXT("Missing live AI, ability setup or animation instance after warm-up"));
				return false;
			}
			Positions.Add(Body->GetActorLocation());
			Revisions.Add(Body->GetMesh()->GetBoneTransformRevisionNumber());
		}

		TArray<double> Times;
		Times.Reserve(Frames);
		int32 PoseFrames = 0;
		double Total = 0.;
		TRACE_BOOKMARK(TEXT("WatchmanScale Begin %s N=%d Run=%d"), *Scene, Count, Run);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			{
				TRACE_CPUPROFILER_EVENT_SCOPE(UW_WatchmanScaleWorldTick);
				const double Start = FPlatformTime::Seconds();
				Test.TickTestWorld(Delta);
				const double Ms = (FPlatformTime::Seconds() - Start) * 1000.;
				Times.Add(Ms);
				Total += Ms;
			}
			for (int32 I = 0; I < Count; ++I)
			{
				const uint32 Revision = Bodies[I]->GetMesh()->GetBoneTransformRevisionNumber();
				PoseFrames += Revision != Revisions[I];
				Revisions[I] = Revision;
			}
		}
		TRACE_BOOKMARK(TEXT("WatchmanScale End %s N=%d Run=%d"), *Scene, Count, Run);
		int32 Moved = 0;
		int32 Active = 0;
		double Travel = 0.;
		for (int32 I = 0; I < Count; ++I)
		{
			auto* AI = Cast<AUWWatchmanAIController>(Bodies[I]->GetController());
			Active += AI && AI->GetBrainComponent() && AI->GetBrainComponent()->IsRunning();
			const double Dist = FVector::Dist2D(Positions[I], Bodies[I]->GetActorLocation());
			Moved += Dist > 1.;
			Travel += Dist;
		}
		Times.Sort();
		// 采用最近秩法统计单次运行内的帧耗分位数。
		const auto Percentile = [&](int32 P) { return Times[(Frames * P + 99) / 100 - 1]; };
		AddInfo(FString::Printf(TEXT("UW_SCALE scene=%s count=%d run=%d frames=%d active=%d moved=%d mean_cm=%.1f pose_pct=%.1f total_ms=%.3f p50_ms=%.4f p95_ms=%.4f p99_ms=%.4f max_ms=%.4f"),
			*Scene, Count, Run, Frames, Active, Moved, Travel / Count, 100. * PoseFrames / (Frames * Count),
			Total, Percentile(50), Percentile(95), Percentile(99), Times.Last()));
		TestEqual(TEXT("Watchmen keep their behavior trees active"), Active, Count);
		TestTrue(TEXT("Patrol work is present in the measured window"), bLocked ? Moved > 0 : Moved == Count);
		if (Door) TestTrue(TEXT("Crowd respects the locked door"), Door->IsLocked() && Door->Angle == 0.f);
		// 计时结束后对同一个实例切换视点，确认离屏预算可逆且关键活动不等待下次距离采样。
		if (bFar && Count == 1 && Run == Repeats)
		{
			auto* Component = Bodies[0]->AnomalyComponent.Get();
			auto* Mesh = Bodies[0]->GetMesh();
			const float FarScore = Component->GetActivitySignificance();
			TestTrue(TEXT("Distant patrol starts below full rate"), FarScore < 1.f);

			// 等待视点采样及可见性宽限期，再以骨骼版本变化统计实际更新帧数。
			auto SamplePose = [&](const FVector& Location, const FRotator& Direction)
			{
				Observer->SetActorLocationAndRotation(Location, Direction);
				PC->SetControlRotation(Direction);
				for (int32 I = 0; I < 36; ++I) Test.TickTestWorld(Delta);
				int32 Changes = 0;
				for (int32 I = 0; I < 24; ++I)
				{
					const uint32 Previous = Mesh->GetBoneTransformRevisionNumber();
					Test.TickTestWorld(Delta);
					Changes += Mesh->GetBoneTransformRevisionNumber() != Previous;
				}
				return Changes;
			};
			const int32 NearUpdates = SamplePose(FVector(780., 0., 160.), FRotator(0., 180., 0.));
			TestTrue(TEXT("Returning to the patrol restores bone updates"),
				Component->GetActivitySignificance() == 1.f && NearUpdates > 0);
			const int32 FarUpdates = SamplePose(Camera, Facing);
			TestTrue(TEXT("Moving away reduces bone updates again"),
				Component->GetActivitySignificance() == FarScore && FarUpdates < NearUpdates);

			const auto DistantPolicy = Mesh->VisibilityBasedAnimTickOption;
			Component->SetCriticalActivity(true);
			TestTrue(TEXT("Critical actions restore full animation immediately even at a distance"),
				Component->GetActivitySignificance() == 1.f
				&& Mesh->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
			Component->SetCriticalActivity(false);
			TestTrue(TEXT("Finishing a critical action immediately restores the distance policy"),
				Component->GetActivitySignificance() == FarScore && Mesh->VisibilityBasedAnimTickOption == DistantPolicy);
			AddInfo(FString::Printf(TEXT("UW_SCALE_TRANSITIONS near=%d/24 far=%d/24 far_score=%.2f"),
				NearUpdates, FarUpdates, FarScore));
		}
		Test.ForwardErrorMessages(this);
	}
	return !HasAnyErrors();
}

#endif
