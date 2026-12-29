#include "Player/UWInvestigatorMotion.h"

#include "Animation/AnimClassInterface.h"
#include "Chooser.h"
#include "ChooserPropertyAccess.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Player/UWInvestigatorCharacter.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "PoseSearch/PoseSearchDerivedData.h"
#endif

// 根据运动查询条件从选择表中获取姿势搜索数据库。
bool FUWMotionQuery::Choose(const UChooserTable* Table, TArray<TObjectPtr<UPoseSearchDatabase>>& Out) const
{
	check(IsInGameThread());
	Out.Reset();
	if (!IsValid(Table) || Table->ResultType != EObjectChooserResultType::ObjectResult)
	{
		return false;
	}

	const auto Parameters = Table->GetContextData();
	const auto* Input = Parameters.Num() == 1 ? Parameters[0].GetPtr<FContextObjectTypeStruct>() : nullptr;
	if (!Input || Input->Struct != StaticStruct() || Input->Direction != EContextObjectDirection::Read)
	{
		return false;
	}

	FUWMotionQuery Query = *this;
	FChooserEvaluationContext Context;
	Context.AddStructParam(Query);
	using FStatus = FObjectChooserBase::EIteratorStatus;
	UChooserTable::EvaluateChooser(Context, Table,
		// 收集选择表返回的姿势搜索数据库。
		FObjectChooserBase::FObjectChooserIteratorCallback::CreateLambda([&Out](UObject* Candidate)
		{
			UPoseSearchDatabase* Database = Cast<UPoseSearchDatabase>(Candidate);
			if (!IsValid(Database))
			{
				return FStatus::Failed;
			}
			Out.AddUnique(Database);
			return FStatus::Continue;
		}));
	return !Out.IsEmpty();
}

// 初始化运动匹配节点和数据库选择表。
void UUWInvestigatorAnimInstance::InitializeMatching()
{
	bMatchingActive = false;
	bReportedSearchFailure = false;
	MatchingNode = nullptr;
	LoadedChooser = nullptr;
	SearchDatabase = nullptr;
	Candidates.Reset();
	History.Samples.Reset();
	Trajectory.Samples.Reset();
	LastIntent = FVector::ZeroVector;
	PhaseRemaining = FallSpeed = ExitWindow = FootPlacementAlpha = 0.f;
	bWasVaulting = false;
	MotionQuery = {};
#if WITH_EDITOR
	MatchedPose = {};
#endif
	// Resolve the node on this instance. Never mutate the AnimBP CDO or a shared database.
	if (const auto* Class = IAnimClassInterface::GetFromClass(GetClass()))
	{
		for (FStructProperty* Property : Class->GetAnimNodeProperties())
		{
			if (Property && Property->Struct == FAnimNode_MotionMatching::StaticStruct())
			{
				MatchingNode = Property;
				break;
			}
		}
	}
	if (!MatchingNode.Get())
	{
		UE_LOG(LogTemp, Error, TEXT("%s: missing Motion Matching node."), *GetPathName());
		return;
	}
	LoadedChooser = MotionChooser.LoadSynchronous();
	if (!LoadedChooser)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: cannot load Motion Chooser '%s'. Check LocalGASP."), *GetPathName(), *MotionChooser.ToString());
	}
}

// 根据移动意图和速度判断当前运动阶段。
FUWMotionQuery UUWInvestigatorAnimInstance::ClassifyMotion(const AUWInvestigatorCharacter& Player, float DeltaSeconds)
{
	using EGait = EUWMotionGait;
	using EPhase = EUWMotionPhase;
	const auto* Movement = Player.GetCharacterMovement();
	const FVector Velocity = Player.GetVelocity();
	const float Yaw = Player.GetActorRotation().Yaw;
	const bool bLow = Player.bIsCrouched;
	// Keyboard reversals pass through zero speed while acceleration stays held.
	// Preserve the pivot across that instant, but let a real release brake immediately.
	const FVector Acceleration = Movement->GetCurrentAcceleration().GetSafeNormal2D();
	const bool bReversing = !LastIntent.IsNearlyZero() && LastIntent.Dot(Acceleration) < 0.0;
	const bool bPivoting = MotionQuery.Phase == EPhase::Pivot && PhaseRemaining > 0.f;
	const FVector Intent = Velocity.SizeSquared2D() > 4.0 || bReversing || bPivoting
		? Acceleration : FVector::ZeroVector;
	const bool bMoving = !Intent.IsNearlyZero();
	const bool bRun = Player.HasSprintIntent();
	PhaseRemaining = FMath::Max(0.f, PhaseRemaining - DeltaSeconds);
	ExitWindow = FMath::Max(0.f, ExitWindow - DeltaSeconds);

	FUWMotionQuery Next;
	Next.bCrouched = bLow;
	Next.Gait = bMoving ? (bRun ? EGait::Run : EGait::Walk) : EGait::Idle;
	if (Movement->IsFalling())
	{
		FallSpeed = FMath::Max(FallSpeed, float(-Velocity.Z));
		if (FallSpeed > FallThreshold)
		{
			Next.Gait = EGait::Idle;
			Next.Phase = EPhase::Fall;
			PhaseRemaining = 0.f;
			Next.bCrouched = false;
			LastIntent = FVector::ZeroVector;
			return Next;
		}
		return MotionQuery;
	}

	const bool bChangedStance = bLow != MotionQuery.bCrouched;
	if (bChangedStance)
	{
		PhaseRemaining = 0.f;
	}
	if (FallSpeed > LandingThreshold && !bLow)
	{
		Next.Phase = FallSpeed > HardLandingThreshold ? EPhase::HardLand : EPhase::Land;
		PhaseRemaining = Next.Phase == EPhase::HardLand ? TransitionWindows.HardLand : TransitionWindows.Land;
	}
	else if (bMoving && ExitWindow > 0.f && !bLow && Intent.Dot(Player.GetActorForwardVector()) > 0.65)
	{
		Next.Phase = EPhase::ExitVault;
		PhaseRemaining = TransitionWindows.ExitVault;
		ExitWindow = 0.f;
	}
	else if (bMoving && !LastIntent.IsNearlyZero()
		&& LastIntent.Dot(Intent) < FMath::Cos(FMath::DegreesToRadians(PivotThreshold)))
	{
		Next.Phase = EPhase::Pivot;
		PhaseRemaining = bLow ? TransitionWindows.CrouchPivot : TransitionWindows.Pivot;
	}
	else if (bMoving && LastIntent.IsNearlyZero())
	{
		Next.Phase = EPhase::Start;
		PhaseRemaining = bLow ? TransitionWindows.CrouchStart : TransitionWindows.Start;
	}
	else if (!bMoving && !LastIntent.IsNearlyZero())
	{
		Next.Gait = bLow || MotionQuery.Gait != EGait::Run ? EGait::Walk : EGait::Run;
		Next.Phase = EPhase::Stop;
		PhaseRemaining = Next.Gait == EGait::Run ? TransitionWindows.RunStop : TransitionWindows.Stop;
	}
	else if (PhaseRemaining > 0.f)
	{
		Next = MotionQuery;
		if (bMoving)
		{
			Next.Gait = bRun ? EGait::Run : EGait::Walk;
		}
	}
	else if (bMoving)
	{
		Next.Phase = EPhase::Move;
	}
	else if (FMath::Abs(FRotator::NormalizeAxis(Yaw - RestYaw)) >= TurnThreshold)
	{
		Next.Phase = EPhase::Turn;
		RestYaw = Yaw;
		PhaseRemaining = TransitionWindows.Turn;
	}
	if (bMoving || bChangedStance)
	{
		RestYaw = Yaw;
	}
	FallSpeed = 0.f;
	LastIntent = Intent;
	return Next;
}

// 更新预测轨迹并为运动匹配节点选择数据库。
void UUWInvestigatorAnimInstance::UpdateMatching(const AUWInvestigatorCharacter& Player, float DeltaSeconds)
{
	if (!LoadedChooser || !MatchingNode.Get() || DeltaSeconds <= UE_SMALL_NUMBER)
	{
		return;
	}

	const FVector Position = Player.GetActorLocation();
	const bool bVaulting = Player.IsVaulting();
	const bool bReset = History.Samples.IsEmpty() || bWasVaulting != bVaulting
		|| FVector::DistSquared(LastLocation, Position) > FMath::Square(150.0) || DeltaSeconds > 0.25f;
	if (bReset)
	{
		History.Samples.Reset();
		LastDesiredYaw = Player.GetViewRotation().Yaw;
		RestYaw = Player.GetActorRotation().Yaw;
		LastIntent = FVector::ZeroVector;
		PhaseRemaining = FallSpeed = 0.f;
		ExitWindow = bWasVaulting && !bVaulting ? TransitionWindows.ExitInputWindow : 0.f;
	}
	bWasVaulting = bVaulting;
	LastLocation = Position;

	// History and prediction straddle all sample offsets in the Dense CMC schemas.
	UPoseSearchTrajectoryLibrary::PoseSearchGenerateTransformTrajectory(this, Prediction, DeltaSeconds,
		History, LastDesiredYaw, Trajectory, 0.04f, 12, 0.1f, 8);

	const FUWMotionQuery Next = bVaulting ? FUWMotionQuery{} : ClassifyMotion(Player, DeltaSeconds);
	if (Candidates.IsEmpty() || MotionQuery != Next)
	{
		MotionQuery = Next;
		MotionQuery.Choose(LoadedChooser, Candidates);
	}

	using EPhase = EUWMotionPhase;
	if (MotionQuery.Phase == EPhase::Move)
	{
		MatchingRate = MotionQuery.bCrouched ? CrouchedRate : LocomotionRate;
		MatchingRate.Min = FMath::Clamp(MatchingRate.Min, 0.2f, 3.f);
		MatchingRate.Max = FMath::Clamp(MatchingRate.Max, MatchingRate.Min, 3.f);
	}
	else
	{
		// A stop, planted turn or landing must finish even when the capsule is stationary.
		MatchingRate = FFloatInterval(1.f, 1.f);
	}
	const bool bGrounded = !bVaulting && Player.GetCharacterMovement()->IsMovingOnGround();
	FootPlacementAlpha = FMath::FInterpConstantTo(FootPlacementAlpha, bGrounded ? 1.f : 0.f, DeltaSeconds, 10.f);

	auto* Node = MatchingNode.Get()->ContainerPtrToValuePtr<FAnimNode_MotionMatching>(this);
	bool bSearchFailed = Candidates.IsEmpty();
	bMatchingActive = !bSearchFailed && !Trajectory.Samples.IsEmpty();
	for (const UPoseSearchDatabase* DB : Candidates)
	{
		if (!DB || !DB->Schema)
		{
			bSearchFailed = true;
			bMatchingActive = false;
			break;
		}
#if WITH_EDITOR
		// The first editor launch can be building derived data. Do not block gameplay on DDC.
		using namespace UE::PoseSearch;
		const auto Result = FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex(DB,
			ERequestAsyncBuildFlag::ContinueRequest);
		if (Result != EAsyncBuildIndexResult::Success)
		{
			bMatchingActive = false;
			bSearchFailed |= Result == EAsyncBuildIndexResult::Failed;
		}
#endif
	}
	if (bSearchFailed && !bReportedSearchFailure)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: no usable Pose Search database from %s (phase=%d, gait=%d, crouch=%d)."),
			*GetPathName(), *LoadedChooser->GetPathName(), int32(MotionQuery.Phase), int32(MotionQuery.Gait), int32(MotionQuery.bCrouched));
	}
	bReportedSearchFailure = bSearchFailed;
	const auto Interrupt = bReset ? EPoseSearchInterruptMode::ForceInterruptAndInvalidateContinuingPose
		: EPoseSearchInterruptMode::InterruptOnDatabaseChange;
	SearchDatabase = bMatchingActive ? Candidates[0].Get() : nullptr;
	if (bMatchingActive && Candidates.Num() > 1)
	{
		Node->SetDatabasesToSearch(ObjectPtrDecay(Candidates), Interrupt);
	}
	else
	{
		// With a single result the AnimGraph's Database pin is the source of truth.
		Node->ResetDatabasesToSearch(Interrupt);
	}
}

#if WITH_EDITOR
// 在编辑器中读取实际匹配结果，供动画蓝图调试。
void UUWInvestigatorAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	// Read the selected animation only after the parallel graph has completed.
	if (bMatchingActive && MatchingNode.Get() && VaultAlpha < 1.f)
	{
		const auto* Node = MatchingNode.Get()->ContainerPtrToValuePtr<FAnimNode_MotionMatching>(this);
		MatchedPose = Node->GetMotionMatchingState().SearchResult;
	}
	else
	{
		MatchedPose = {};
	}
}
#endif
