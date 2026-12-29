#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"

#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"

// 注册组件之前提供听觉配置，待接管的怪异就绪后再接收声音。
AUWWatchmanAIController::AUWWatchmanAIController()
{
	auto* Ears = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("WatchmanHearing"));
	SetPerceptionComponent(*Ears);
	auto* Hearing = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("WatchmanHearingConfig"));
	Hearing->SetStartsEnabled(false);
	Hearing->DetectionByAffiliation.bDetectEnemies = true;
	Hearing->DetectionByAffiliation.bDetectNeutrals = true;
	Hearing->DetectionByAffiliation.bDetectFriendlies = true;
	Ears->ConfigureSense(*Hearing);
}

// 将位置目标投到附近可走地面，给门边留出胶囊宽度，限制垂直范围以免误投到下一层。
FPathFollowingRequestResult AUWWatchmanAIController::MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath)
{
	if (!MoveRequest.IsUsingPathfinding() || !MoveRequest.IsProjectingGoal() || MoveRequest.IsMoveToActorRequest())
	{
		return Super::MoveTo(MoveRequest, OutPath);
	}
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector Goal = MoveRequest.GetGoalLocation();
	const auto& Agent = GetNavAgentPropertiesRef();
	const float Width = Agent.AgentRadius * 3.f;
	const FVector Extent(Width, Width, Agent.AgentHeight * .8f);
	FNavLocation Ground;
	if (!Nav || !FAISystem::IsValidLocation(Goal) || !Nav->ProjectPointToNavigation(Goal, Ground, Extent, &Agent)
		|| FMath::Abs(Goal.Z - Ground.Location.Z) > Extent.Z)
	{
		return {};
	}
	FAIMoveRequest Projected(MoveRequest);
	Projected.UpdateGoalLocation(Ground.Location);
	Projected.SetProjectGoalLocation(false);
	return Super::MoveTo(Projected, OutPath);
}

// 自动接管可能早于 BeginPlay，重新接管已初始化的角色则无需等待第二次就绪事件。
void AUWWatchmanAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	auto* Body = Cast<AUWAnomalyCharacter>(GetPawn());
	if (!Body || Body != InPawn)
	{
		return;
	}
	if (Body->AnomalyComponent->CanParticipateInConflict() || Body->AnomalyComponent->IsAnomalyDead())
	{
		ConfigureHearing();
	}
	else
	{
		Body->AnomalyComponent->OnAnomalyReady.AddUniqueDynamic(this, &ThisClass::ConfigureHearing);
	}
}

// 等当前怪异的配置就绪后启用听觉，并刷新有效距离。
void AUWWatchmanAIController::ConfigureHearing()
{
	const auto* Body = Cast<AUWAnomalyCharacter>(GetPawn());
	const auto* Definition = Body ? Cast<UUWWatchmanDefinition>(Body->AnomalyDefinition) : nullptr;
	auto* Ears = GetAIPerceptionComponent();
	auto* Hearing = Ears->GetSenseConfig<UAISenseConfig_Hearing>();
	if (!Definition || !Hearing)
	{
		return;
	}
	// 引擎会再乘响度，保证刚到门槛的事件也能传到指定距离。
	const float PatrolLimit = Definition->ListeningRadius / Definition->NoiseThreshold;
	const float ReviveLimit = Definition->WakeRadius / Definition->WakeThreshold;
	Hearing->HearingRange = FMath::Max(PatrolLimit, ReviveLimit);
	Hearing->SetMaxAge(Definition->LoseTrailAfter);
	if (!Ears->IsRegistered())
	{
		Ears->RegisterComponent();
	}
	Ears->ConfigureSense(*Hearing);
	Ears->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ThisClass::Heard);
	Ears->SetSenseEnabled(UAISense_Hearing::StaticClass(), true);
}

// 解除旧角色回调，注销监听器使延迟送达的旧声音无法传给下一个角色。
void AUWWatchmanAIController::OnUnPossess()
{
	if (auto* Body = Cast<AUWAnomalyCharacter>(GetPawn()))
	{
		Body->AnomalyComponent->OnAnomalyReady.RemoveDynamic(this, &ThisClass::ConfigureHearing);
	}
	auto* Ears = GetAIPerceptionComponent();
	Ears->OnTargetPerceptionUpdated.RemoveDynamic(this, &ThisClass::Heard);
	Super::OnUnPossess();
	if (!GetPawn() && Ears->IsRegistered())
	{
		Ears->UnregisterComponent();
	}
}

// 只转发新收到的听觉刺激，忽略遗忘通知。
void AUWWatchmanAIController::Heard(AActor* Source, FAIStimulus Stimulus)
{
	if (Stimulus.WasSuccessfullySensed() && Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>())
	{
		if (auto* Rule = UUWWatchmanComponent::FindWatchman(GetPawn()))
		{
			Rule->Hear(Source, Stimulus.StimulusLocation, Stimulus.Strength, Stimulus.Tag);
		}
	}
}
