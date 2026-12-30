#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/TrajectoryTypes.h"
#include "Curves/CurveVector.h"
#include "Player/UWInvestigatorMotion.h"
#include "PoseSearch/PoseSearchResult.h"
#include "PoseSearch/PoseSearchTrajectoryLibrary.h"
#include "Engine/DataAsset.h"
#include "UWInvestigatorAnimInstance.generated.h"

class UAnimSequence;
class UBlendSpace;
class AUWInvestigatorCharacter;

/** 调查员的原地动作集。两个混合空间的横轴均为移动方向角。 */
UCLASS(BlueprintType, meta=(DisplayName="调查员动作集"))
class THEUNWRITTENRULES_API UUWInvestigatorMotionSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// 纵轴数值 0、1、2 依次表示待机、行走、奔跑。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作", meta=(DisplayName="站立移动混合空间"))
	TObjectPtr<UBlendSpace> Standing;

	// 纵轴数值 0、1 分别表示蹲伏待机、蹲行。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作", meta=(DisplayName="蹲伏移动混合空间"))
	TObjectPtr<UBlendSpace> Crouching;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作", meta=(DisplayName="翻越动画"))
	TObjectPtr<UAnimSequence> Vault;

	// 动画按原速播放时与步幅匹配的地面速度。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|步幅", meta=(DisplayName="参考行走速度", ClampMin="1", Units="cm/s"))
	float ReferenceWalkSpeed = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|步幅", meta=(DisplayName="参考冲刺速度", ClampMin="1", Units="cm/s"))
	float ReferenceSprintSpeed = 470.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|步幅", meta=(DisplayName="参考蹲行速度", ClampMin="1", Units="cm/s"))
	float ReferenceCrouchSpeed = 115.f;

	// 检查翻越动画和运动曲线是否齐全。
	bool IsComplete() const;

	// 以归一化动画时间采样翻越轨迹。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|翻越", meta=(DisplayName="翻越根骨骼位移曲线"))
	FRuntimeVectorCurve VaultRoot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|翻越", meta=(DisplayName="翻越头部位移曲线"))
	FRuntimeVectorCurve VaultHead;

	// 三个分量依次修正伸手距离、高度和落地位置。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|翻越", meta=(DisplayName="翻越位移修正曲线"))
	FRuntimeVectorCurve VaultWarp;

	// 参考动画中的手部支撑距离和栏杆高度，单位为厘米。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作|翻越", meta=(DisplayName="参考扶握位置"))
	FVector2D ReferenceGrip = FVector2D::ZeroVector;

	// 按翻越进度采样动作曲线。
	// Reconstruct only the visual motion. All inputs and outputs are relative to takeoff.
	bool SampleVault(float Phase, const FVector& Grip, const FVector& Landing,
		FVector& Body, FVector& View) const;
};

/** 全身和第一人称动画共用的手腕目标，AnimGraph 仅读取游戏线程快照。 */
UCLASS(Abstract, Transient)
class THEUNWRITTENRULES_API UUWInvestigatorGripAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	FVector CarryRightTarget = FVector::ZeroVector;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	FVector CarryLeftTarget = FVector::ZeroVector;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	float CarryRightAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	float CarryLeftAlpha = 0.f;
};

/** Game-thread snapshot for the investigator AnimGraph. Only the capsule drives gameplay movement. */
UCLASS(Transient, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorAnimInstance : public UUWInvestigatorGripAnimInstance
{
	GENERATED_BODY()

public:
	// 初始化调查员动画状态和运动匹配数据。
	virtual void NativeInitializeAnimation() override;
	// 根据角色运动和姿态更新动画参数。
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
#if WITH_EDITOR
	// 在编辑器中读取实际匹配结果，供动画蓝图调试。
	virtual void NativePostEvaluateAnimation() override;
#endif

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching")
	TSoftObjectPtr<UChooserTable> MotionChooser;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FPoseSearchTrajectoryData Prediction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FUWMotionWindows TransitionWindows;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching", meta=(ClampMin="0", Units="cm/s"))
	float FallThreshold = 130.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching", meta=(ClampMin="0", Units="cm/s"))
	float LandingThreshold = 190.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching", meta=(ClampMin="0", Units="cm/s"))
	float HardLandingThreshold = 620.f;

	// Wider limits for slow crouch-walking than for walking and running.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FFloatInterval LocomotionRate = FFloatInterval(0.75f, 1.65f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FFloatInterval CrouchedRate = FFloatInterval(0.4f, 1.1f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching", meta=(ClampMin="10", ClampMax="80", Units="deg"))
	float TurnThreshold = 32.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Motion Matching", meta=(ClampMin="30", ClampMax="175", Units="deg"))
	float PivotThreshold = 65.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FUWMotionQuery MotionQuery;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	TObjectPtr<UPoseSearchDatabase> SearchDatabase;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FTransformTrajectory Trajectory;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FFloatInterval MatchingRate = FFloatInterval(1.f, 1.f);

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	bool bMatchingActive = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	float FootPlacementAlpha = 0.f;

#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Motion Matching")
	FPoseSearchBlueprintResult MatchedPose;
#endif

	// 保留已保存的资产路径，蓝图只选择一个动作集。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Animation", meta=(DisplayName="Motion Set"))
	TSoftObjectPtr<UUWInvestigatorMotionSet> PreferredMotion;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UUWInvestigatorMotionSet> ActiveMotion;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UAnimSequence> VaultSequence;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float CrouchAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float VaultAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float VaultSeconds = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	TObjectPtr<UAnimSequence> CarryAnimation;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	float CarryAnimationTime = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	float CarryAnimationAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	FRotator CarryArmRotation = FRotator::ZeroRotator;

private:
	// 更新右臂持物动画或物理手柄的握点，放下后平滑恢复移动姿势。
	void UpdateCarryPose(const AUWInvestigatorCharacter& Player, float DeltaSeconds);
	// 使用翻越组件的进度更新动作时间和混合权重。
	void UpdateVaultAnimation(const AUWInvestigatorCharacter& Player, float DeltaSeconds);
	// 初始化运动匹配节点和数据库选择表。
	void InitializeMatching();
	// 更新预测轨迹并为运动匹配节点选择数据库。
	void UpdateMatching(const AUWInvestigatorCharacter& Player, float DeltaSeconds);
	// 根据移动意图和速度判断当前运动阶段。
	FUWMotionQuery ClassifyMotion(const AUWInvestigatorCharacter& Player, float DeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<UChooserTable> LoadedChooser;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPoseSearchDatabase>> Candidates;

	TFieldPath<FStructProperty> MatchingNode;
	FTransformTrajectory History;
	FVector LastLocation = FVector::ZeroVector;
	FVector LastIntent = FVector::ZeroVector;
	float LastDesiredYaw = 0.f;
	float RestYaw = 0.f;
	float PhaseRemaining = 0.f;
	float FallSpeed = 0.f;
	float ExitWindow = 0.f;
	bool bWasVaulting = false;
	bool bReportedSearchFailure = false;
};

/** Attenuates the template's standing spine correction for already folded poses. */
UCLASS(Transient, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorViewAnimInstance : public UUWInvestigatorGripAnimInstance
{
	GENERATED_BODY()

public:
	// 根据全身动画的蹲伏与翻越权重调整第一人称站姿。
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|View")
	float StandingWarp = 1.f;

	/** 只影响第一人称右手挂载。数值越高，移动时保留的肩部摆动越少。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Carry", meta=(DisplayName="持物稳定度", ClampMin="0", ClampMax="1"))
	float HoldStability = .88f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	float HeldArmAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	FRotator HeldArmRotation = FRotator::ZeroRotator;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Carry")
	FVector HeldArmOffset = FVector::ZeroVector;

private:
	FVector SmoothedShoulder = FVector::ZeroVector;
};
