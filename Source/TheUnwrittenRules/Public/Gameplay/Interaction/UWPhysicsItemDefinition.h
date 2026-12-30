#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UWPhysicsItemDefinition.generated.h"

class UAnimSequence;
class USoundAttenuation;
class USoundBase;

UENUM(BlueprintType)
enum class EUWCarryMode : uint8
{
	PhysicsHandle UMETA(DisplayName="物理手柄"),
	AttachToHand UMETA(DisplayName="手部挂载")
};

UCLASS(BlueprintType, meta=(DisplayName="物理交互物品配置"))
class THEUNWRITTENRULES_API UUWPhysicsItemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品", meta=(DisplayName="物品名称"))
	FText ItemName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品", meta=(DisplayName="质量", ClampMin="0.01", Units="kg"))
	float MassKg = 1.f;

	/** 静止时只保留查询碰撞，重新拿起时恢复物理模拟。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品", meta=(DisplayName="落稳后固定"))
	bool bLockWhenSettled = false;

	/** 固定后恢复原有角色阻挡，关闭时允许角色直接走过。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品", meta=(DisplayName="固定后阻挡角色", EditCondition="bLockWhenSettled"))
	bool bBlockPawnWhenSettled = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="持有方式"))
	EUWCarryMode CarryMode = EUWCarryMode::PhysicsHandle;

	/** 从收臂到前伸的右手持物序列，按持物距离采样。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="右手持物动画", EditCondition="CarryMode == EUWCarryMode::AttachToHand", EditConditionHides))
	TObjectPtr<UAnimSequence> HoldAnimation;

	/** 对应动画首帧和末帧的持物距离，单位为厘米。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="动画距离范围", EditCondition="CarryMode == EUWCarryMode::AttachToHand", EditConditionHides))
	FFloatInterval HoldAnimationRange = FFloatInterval(20.f, 50.f);

	/** 将物品的右手握点对齐手腕后，调整物品相对右手骨骼的朝向。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="手部挂载旋转", EditCondition="CarryMode == EUWCarryMode::AttachToHand", EditConditionHides))
	FRotator HandRotation = FRotator::ZeroRotator;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="持物距离", ClampMin="20", Units="cm"))
	float HoldDistance = 50.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="双手抓取"))
	bool bTwoHanded = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="右手握点", Units="cm"))
	FVector RightGrip = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="左手握点", EditCondition="bTwoHanded", Units="cm"))
	FVector LeftGrip = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="重物（持有时禁止冲刺）"))
	bool bHeavy = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="拿取", meta=(DisplayName="持物移速倍率", ClampMin="0.05", ClampMax="1"))
	float MoveSpeedMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="投掷", meta=(DisplayName="允许投掷"))
	bool bCanThrow = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="投掷", meta=(DisplayName="投掷冲量", ClampMin="0", EditCondition="bCanThrow"))
	float ThrowImpulse = 850.f;

	/** 仅限制松手后与角色、活动刚体或移动障碍碰撞的反弹，正常投掷和落地沿用物理材质。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="受撞限制", meta=(DisplayName="受撞后水平速度上限", ClampMin="0", Units="cm/s"))
	float MaxDeflectedSpeed = 160.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="受撞限制", meta=(DisplayName="受撞后上升速度上限", ClampMin="0", Units="cm/s"))
	float MaxDeflectedRiseSpeed = 90.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="受撞限制", meta=(DisplayName="受撞后旋转速度上限", ClampMin="0", Units="deg/s"))
	float MaxDeflectedSpin = 360.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="碰撞声音", meta=(DisplayName="最低撞击速度", ClampMin="1", Units="cm/s"))
	float ImpactThreshold = 90.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="碰撞声音", meta=(DisplayName="碰撞音效"))
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="碰撞声音", meta=(DisplayName="声音衰减"))
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="碰撞声音", meta=(DisplayName="AI 听觉响度", ClampMin="0"))
	float NoiseLoudness = .6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="碰撞声音", meta=(DisplayName="AI 传播半径", ClampMin="0", Units="cm"))
	float NoiseRange = 2400.f;
};
