#include "Anomalies/Watchman/AI/UWWatchmanAIController.h"

#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Watchman/Components/UWWatchmanComponent.h"
#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Gameplay/Interaction/UWDoor.h"
#include "Navigation/PathFollowingComponent.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "NavigationData.h"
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

namespace
{
	// 只处理路径实际穿过的门洞，忽略沿墙经过和不同楼层的门。
	bool CrossesDoor(const AUWDoor& Door, const FVector& From, const FVector& To, float Margin)
	{
		const FVector Normal = Door.GetActorRightVector();
		const FVector Center = Door.GetDoorwayCenter();
		const double Start = (From - Center).Dot(Normal);
		const double End = (To - Center).Dot(Normal);
		if (Start * End > 0. || FMath::IsNearlyZero(Start - End)) return false;
		const FVector Offset = FMath::Lerp(From, To, Start / (Start - End)) - Center;
		return FMath::Abs(Offset.Z) < 150. && FMath::Abs(Offset.Dot(Door.GetActorForwardVector())) < Door.GetDoorWidth() * .5 + Margin;
	}
}

// 只在确实需要绕门时分配，导航系统持有异步查询，控制器持有本次试探的进度。
struct FUWWatchmanDetour
{
	TWeakObjectPtr<AUWDoor> Door;
	FNavPathWeakPtr Original;
	FNavPathSharedPtr First;
	FVector Start;
	FVector End;
	FVector Via;
	double PathTime = 0.;
	double RetryAfter = 0.;
	float Angle = 0.f;
	bool bLocked = false;
	uint32 QueryID = INVALID_NAVQUERYID;
	int32 NextHint = 0;

	// 门状态、出发点或目的地明显变化后，原先的失败记录立即作废。
	bool Matches(const AUWDoor& Other, const FVector& From, const FVector& To) const
	{
		return Door.Get() == &Other && Other.IsLocked() == bLocked && FMath::IsNearlyEqual(Other.Angle, Angle)
			&& Start.Equals(From, 40.) && End.Equals(To, 40.);
	}
};

// 只暂停和恢复本次移动，门负责区分暂时占用、已经放行和确实受阻。
void AUWWatchmanAIController::UpdateDoorPassage()
{
	APawn* AgentPawn = GetPawn();
	auto* Follower = GetPathFollowingComponent();
	if (!AgentPawn || !Follower) return;
	const auto Id = Follower->GetCurrentRequestId();
	const auto Status = Follower->GetStatus();
	const bool bWaiting = DoorRequest.IsValid() && DoorRequest.IsEquivalent(Id) && Status == EPathFollowingStatus::Paused;
	auto* Door = WaitingDoor.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bWaiting)
	{
		if (DoorRequest.IsValid()) ClearDoorWait();
		if (Status != EPathFollowingStatus::Moving || !Follower->GetPath() || !Follower->GetPath()->IsValid()) return;

		// 只向当前路径上最近的门发出请求，避免同时打开多扇门。
		const FVector Feet = AgentPawn->GetNavAgentLocation();
		const FVector Next = Follower->GetCurrentTargetLocation();
		TArray<FOverlapResult> Nearby;
		GetWorld()->OverlapMultiByObjectType(Nearby, AgentPawn->GetActorLocation(), FQuat::Identity,
			FCollisionObjectQueryParams(UUWNoiseLibrary::DoorChannel), FCollisionShape::MakeSphere(260.f),
			FCollisionQueryParams(SCENE_QUERY_STAT(WatchmanDoor), false, AgentPawn));
		Door = nullptr;
		double Nearest = FMath::Square(245.);
		for (const auto& Overlap : Nearby)
		{
			auto* Candidate = Cast<AUWDoor>(Overlap.GetActor());
			if (!Candidate) continue;
			const double Distance = FVector::DistSquared(Candidate->GetDoorwayCenter(), AgentPawn->GetActorLocation());
			if (Distance < Nearest && CrossesDoor(*Candidate, Feet, Next, AgentPawn->GetSimpleCollisionRadius()))
			{
				Nearest = Distance;
				Door = Candidate;
			}
		}
		if (!Door) return;
	}

	const auto Result = Door ? Door->RequestPassage(AgentPawn) : EUWDoorPassageResult::Passable;
	if (!Id.IsEquivalent(Follower->GetCurrentRequestId())) return;
	if (Result == EUWDoorPassageResult::Passable)
	{
		if (bWaiting) FinishDoorWait(false);
		return;
	}
	if (!bWaiting)
	{
		WaitingDoor = Door;
		DoorRequest = Id;
		DoorDeadline = Now + 3.;
		Follower->PauseMove(Id);
	}
	// 家具拖慢门扇时，只要门仍在转动就等待实际结果，停住受阻后再绕行。
	if (Result == EUWDoorPassageResult::Waiting && (Door->IsMoving() || Now < DoorDeadline)) return;
	if (!Detour) BeginDetour(*Door);
}

// 全部候选都失败后，同一只巡夜人在一秒内不为相同的阻塞重复计算。
void AUWWatchmanAIController::BeginDetour(AUWDoor& Door)
{
	const auto Path = GetPathFollowingComponent()->GetPath();
	if (!Path || !Path->IsValid())
	{
		FinishDoorWait(true);
		return;
	}
	const FVector Feet = GetPawn()->GetNavAgentLocation();
	const FVector Goal = Path->GetEndLocation();
	if (LastFailure && GetWorld()->GetTimeSeconds() < LastFailure->RetryAfter && LastFailure->Matches(Door, Feet, Goal))
	{
		FinishDoorWait(true);
		return;
	}
	LastFailure.Reset();

	// 仅游戏线程访问弱引用，同一世界最多四只同时试探，其余保持暂停并等待服务重试。
	static TArray<TWeakObjectPtr<AUWWatchmanAIController>, TInlineAllocator<4>> Active;
	int32 Count = 0;
	for (int32 I = Active.Num() - 1; I >= 0; --I)
	{
		const auto* AI = Active[I].Get();
		if (!AI || !AI->Detour) Active.RemoveAtSwap(I);
		else if (AI->GetWorld() == GetWorld()) ++Count;
	}
	if (Count >= 4) return;

	Detour = MakeShared<FUWWatchmanDetour>();
	Detour->Door = &Door;
	Detour->Original = Path;
	Detour->Start = Feet;
	Detour->End = Goal;
	Detour->PathTime = Path->GetTimeStamp();
	Detour->Angle = Door.Angle;
	Detour->bLocked = Door.IsLocked();
	Active.Add(this);
	QueryDetourLeg();
}

// 保留原导航数据和过滤器。两侧各试探六个入口，第一段有效后才请求第二段。
void AUWWatchmanAIController::QueryDetourLeg()
{
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const auto Path = Detour->Original.Pin();
	const auto* Data = Path ? Path->GetNavigationDataUsed() : nullptr;
	if (!Nav || !Data)
	{
		FinishDoorWait(true);
		return;
	}
	const auto& Door = *WaitingDoor.Get();
	const auto& Agent = GetNavAgentPropertiesRef();
	const float Radius = GetPawn()->GetSimpleCollisionRadius();
	FVector Center = Door.GetDoorwayCenter();
	Center.Z = Detour->Start.Z;
	const FVector Extent(Radius * 2., Radius * 2., Agent.AgentHeight * .5);
	while (!Detour->First)
	{
		if (Detour->NextHint >= 12)
		{
			LastFailure = Detour;
			LastFailure->RetryAfter = GetWorld()->GetTimeSeconds() + 1.;
			FinishDoorWait(true);
			return;
		}
		const int32 Hint = Detour->NextHint++;
		const float Side = Hint % 2 == 0 ? 1.f : -1.f;
		const FVector Shift = Door.GetActorForwardVector() * (Door.GetDoorWidth() * (Hint / 2 + 1) + Radius);
		FNavLocation Via;
		if (!Nav->ProjectPointToNavigation(Center + Shift * Side, Via, Extent, Data, Path->GetFilter())
			|| FMath::Abs((Via.Location - Center).Dot(Door.GetActorRightVector())) > Radius) continue;
		Detour->Via = Via.Location;
		break;
	}

	const FVector From = Detour->First ? Detour->Via : Detour->Start;
	const FVector To = Detour->First ? Detour->End : Detour->Via;
	FPathFindingQuery Query(this, *Data, From, To, Path->GetFilter());
	Query.SetAllowPartialPaths(false);
	Detour->QueryID = Nav->FindPathAsync(Agent, Query, FNavPathQueryDelegate::CreateUObject(this, &ThisClass::OnDetourLeg));
	if (Detour->QueryID == INVALID_NAVQUERYID) FinishDoorWait(true);
}

// 导航系统在游戏线程派发结果。门、目标或移动已改变时，不让旧回调写回新路径。
void AUWWatchmanAIController::OnDetourLeg(uint32 QueryID, ENavigationQueryResult::Type Result, FNavPathSharedPtr Leg)
{
	if (!Detour || QueryID != Detour->QueryID) return;
	Detour->QueryID = INVALID_NAVQUERYID;
	auto* Follower = GetPathFollowingComponent();
	if (!GetPawn() || !Follower || !DoorRequest.IsEquivalent(Follower->GetCurrentRequestId())
		|| Follower->GetStatus() != EPathFollowingStatus::Paused)
	{
		ClearDoorWait();
		return;
	}
	const auto Path = Detour->Original.Pin();
	const auto* Door = WaitingDoor.Get();
	if (!Door || !Path || Follower->GetPath() != Path || !Path->IsValid() || Path->GetTimeStamp() != Detour->PathTime
		|| !Detour->Matches(*Door, GetPawn()->GetNavAgentLocation(), Path->GetEndLocation()))
	{
		FinishDoorWait(false);
		return;
	}

	bool bValid = Result == ENavigationQueryResult::Success && Leg && Leg->IsValid() && !Leg->IsPartial();
	if (bValid)
	{
		const auto& Points = Leg->GetPathPoints();
		for (int32 I = 1; I < Points.Num(); ++I)
		{
			if (CrossesDoor(*Door, Points[I - 1].Location, Points[I].Location, GetPawn()->GetSimpleCollisionRadius()))
			{
				bValid = false;
				break;
			}
		}
	}
	if (!bValid || !Detour->First)
	{
		Detour->First = bValid ? Leg : nullptr;
		QueryDetourLeg();
		return;
	}

	// 先恢复原移动，再通知跟随组件从新路径第一段开始走。
	const auto First = Detour->First;
	const auto Request = DoorRequest;
	FinishDoorWait(false);
	if (!Request.IsEquivalent(Follower->GetCurrentRequestId()) || Follower->GetPath() != Path) return;
	auto& Points = Path->GetPathPoints();
	Points = First->GetPathPoints();
	Points.Pop();
	Points.Append(Leg->GetPathPoints());
	Path->DoneUpdating(ENavPathUpdateType::NavigationChanged);
}

// 取消仍在导航队列内的请求，释放当前绕路名额。
void AUWWatchmanAIController::ClearDoorWait()
{
	if (Detour && Detour->QueryID != INVALID_NAVQUERYID)
	{
		if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
			Nav->AbortAsyncFindPathRequest(Detour->QueryID);
	}
	Detour.Reset();
	WaitingDoor.Reset();
	DoorRequest = FAIRequestID::InvalidRequest;
}

// 先清理状态，再通知移动组件，避免完成回调误清下一次移动。
void AUWWatchmanAIController::FinishDoorWait(bool bBlocked)
{
	const auto Id = DoorRequest;
	ClearDoorWait();
	auto* Follower = GetPathFollowingComponent();
	if (!Follower || !Id.IsEquivalent(Follower->GetCurrentRequestId()) || Follower->GetStatus() != EPathFollowingStatus::Paused) return;
	if (bBlocked) Follower->OnPathFinished(EPathFollowingResult::Blocked, FPathFollowingResultFlags::None);
	else Follower->ResumeMove(Id);
}

// 行为树中止移动时立即归还名额，避免等待下一次服务更新。
void AUWWatchmanAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (DoorRequest.IsValid() && DoorRequest.IsEquivalent(RequestID)) ClearDoorWait();
	Super::OnMoveCompleted(RequestID, Result);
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
	ClearDoorWait();
	LastFailure.Reset();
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
