#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "GameplayEffectTypes.h"
#include "UWInteractionComponent.generated.h"

class AUWInvestigatorCharacter;
class AUWPhysicsInteractable;
class UAnimSequence;
class UCameraComponent;
class UPhysicsHandleComponent;
class UUWPhysicsItemDefinition;
enum class EFirstPersonPrimitiveType : uint8;

UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent, DisplayName="调查交互"))
class THEUNWRITTENRULES_API UUWInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 普通观察每秒检查二十次，操作期间跟随物理帧。
	UUWInteractionComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互", meta=(DisplayName="交互距离", ClampMin="1", Units="cm"))
	float Reach = 220.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互", meta=(DisplayName="辅助选取半径", ClampMin="0", Units="cm"))
	float AimAssistRadius = 13.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互", meta=(DisplayName="持物距离调节范围", ClampMin="0", Units="cm"))
	float DistanceAdjustment = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互", meta=(DisplayName="脱手距离", ClampMin="1", Units="cm"))
	float BreakDistance = 85.f;

	// 返回当前实际持有的物体。
	UFUNCTION(BlueprintPure, Category="Interaction")
	AUWPhysicsInteractable* GetHeldItem() const;

	// 读取本次操作的锁定目标。
	UFUNCTION(BlueprintPure, Category="Interaction")
	AActor* GetInteractionTarget() const;

	// 按下交互键时重新检测并执行目标的开始事件。
	bool StartInteraction();
	// 松键时按目标类型选择完成、停止或继续持有。
	void ReleaseInteractionInput();
	// 对当前目标执行一次可用的次要交互。
	bool SecondaryInteraction();
	// 由交互能力统一完成或取消当前操作。
	void FinishInteraction(bool bCancelled);
	// 由物品请求抓住当前目标。
	bool StartCarry(AUWPhysicsInteractable* Item);
	// 再次按下交互键，按支撑面距离选择轻放或直接松手。
	void DropHeldItem();
	// 提交本次投掷，释放时施加冲量。
	bool ThrowHeldItem();
	// 将滚轮输入限制在当前持物距离的可调整范围内。
	void AdjustDistance(float Steps);
	// 返回手部挂载的持物序列和归一化伸臂进度。
	UAnimSequence* GetHandAnimation(float& OutReach) const;
	// 仅为物理手柄抓取的物品提供手腕目标。
	bool GetGripTargets(FVector& OutRightWorld, FVector& OutLeftWorld, bool& bOutTwoHands) const;

	DECLARE_DELEGATE_OneParam(FStopInteraction, bool);
	FStopInteraction OnStopRequested;

protected:
	// 缓存调查员视角并创建随角色回收的物理约束。
	virtual void BeginPlay() override;
	// 清除仍在操作中的对象。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// 更新焦点、长按进度或持物约束。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	// 检查发起交互和维持操作所需的角色状态。
	bool CanInteract() const;
	// 先精确命中，失败后在小范围内选择靠近准心且无遮挡的目标。
	UObject* FindTarget(FUWInteractionOption& Option, FVector* OutPoint = nullptr) const;
	// 持续操作的目标允许离开准心，但玩家不能远离初始接触点或隔墙操作。
	bool CanReachAnchor() const;
	// 只在操作状态变化时刷新本地提示。
	void ShowPrompt(const FText& Text, EUWInteractionHint Hint = EUWInteractionHint::Tap,
		const FText& Secondary = FText::GetEmpty());
	// 根据视角、持物距离和滚轮偏移计算目标姿态。
	FTransform CarryGoal(const UUWPhysicsItemDefinition& Config) const;
	// 把物品的右手握点对齐第一人称手腕。
	bool AttachToHand(AUWPhysicsInteractable& Item);
	// 解除手柄或右手挂载，让普通松手和投掷从墙体靠近玩家的一侧开始。
	void ReleaseGrip(AUWPhysicsInteractable* Item);
	// 确认挂载有效，或更新手柄并检查物品是否被挡住。
	bool UpdateCarry();
	// 按实际碰撞形状向下检测可供轻放的支撑面。
	bool FindPlacement(double& OutZ) const;
	// 根据当前落差显示放下或轻放，保留原有投掷提示。
	void ShowCarryPrompt();
	// 沿竖直方向平滑下放，支撑失效时恢复正常掉落。
	void UpdatePlacement();
	// 解除物理约束、移速效果和持有标签。
	void ReleaseItem(bool bCancelled);

	UPROPERTY(Transient)
	TObjectPtr<AUWInvestigatorCharacter> Player;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> Handle;

	TWeakObjectPtr<UObject> ActiveTarget;
	TWeakObjectPtr<AUWPhysicsInteractable> Held;
	FActiveGameplayEffectHandle SpeedEffect;
	FText LastPrompt;
	FText LastSecondary;
	float Duration = 0.f;
	float Elapsed = 0.f;
	float DistanceOffset = 0.f;
	float NextPlacementPreview = 0.f;
	TOptional<double> PlacementStartZ;
	double PlacementEndZ = 0.;
	EFirstPersonPrimitiveType OriginalViewType{};
	bool bHandAttached = false;
	bool bHeavy = false;
	bool bThrowPending = false;
	bool bTapOrHold = false;
	FVector InteractionAnchor = FVector::ZeroVector;
	EUWInteractionHint LastHint = EUWInteractionHint::Tap;
};
