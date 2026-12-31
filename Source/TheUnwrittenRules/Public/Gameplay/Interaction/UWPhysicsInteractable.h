#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "UWPhysicsInteractable.generated.h"

class AUWDoor;
class UUWPhysicsItemDefinition;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWPhysicsInteractable : public AActor, public IUWInteractable
{
	GENERATED_BODY()

public:
	// 创建可抓取的物理根组件。
	AUWPhysicsInteractable();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="物品")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品", meta=(DisplayName="物品配置"))
	TObjectPtr<UUWPhysicsItemDefinition> Definition;

	// 只对有配置、未被持有的物品显示拿取提示。
	virtual FUWInteractionOption QueryInteraction_Implementation(APawn* User) const override;
	// 让当前调查员的组件建立物理约束。
	virtual bool BeginInteraction_Implementation(APawn* User) override;
	enum class EDoorPushState : uint8 { Blocked, Waiting, Ready };

	// 区分不可推动、需要等待落地和可以立即施力的物品。
	EDoorPushState GetDoorPushState(const AUWDoor& Door) const;
	// 首次接触时唤醒刚体，后续接触保持已有速度和碰撞冷却。
	void BeginDoorPush(AUWDoor& Door, APawn* Pusher);

	// 开始持有，清空上一次落地的责任人。
	void GrabbedBy(APawn* User);

	enum class ERelease : uint8 { Free, Drop, Place, Throw, ThrowSpent, Pushed };

	// 记录松手方式和起始高度，投掷首次命中后只保留弹跳状态。
	void ReleasedBy(APawn* User, ERelease Mode);

	// 在首次有效投掷碰撞时通知物品蓝图，可由特殊遗物检查其专属弱点。
	UFUNCTION(BlueprintImplementableEvent, Category="Interaction", meta=(DisplayName="投掷命中"))
	void OnThrownImpact(APawn* Thrower, AActor* HitActor, const FHitResult& Hit);

protected:
	// 读取物品的质量并订阅物理碰撞。
	virtual void BeginPlay() override;
	// 移除承重物品时让上面的物品重新下落。
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
	// 限制外物传入的反弹速度，不改变重力下落和静态地面碰撞。
	void LimitDeflection();

	// 按冲量和间隔过滤连续接触，为每次有效弹跳广播声音。
	UFUNCTION()
	void OnImpact(UPrimitiveComponent* HitComponent, AActor* Other, UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse, const FHitResult& Hit);

	// 短时观察初次落地或松手后的物理状态。
	void WatchMotion();
	// 将落稳的物品固定为可承重的实体。
	void Settle();
	// 向下扫过物品的实际碰撞体，查找脚下的实体支撑。
	UPrimitiveComponent* FindSupport() const;
	// 拿起、推动或移除物品时解除支撑并唤醒上层。
	void ReleaseStack(AUWDoor* Door = nullptr, APawn* Pusher = nullptr);
	// 等角色离开物品内部后恢复阻挡。
	void RestoreBlocking();
	// 等离开持有者胶囊再恢复碰撞，在物体停稳时解除旧归属。
	void CheckRelease();

	FTimerHandle ReleaseTimer;
	TWeakObjectPtr<AUWPhysicsInteractable> Support;
	TArray<TWeakObjectPtr<AUWPhysicsInteractable>> SupportedItems;
	TWeakObjectPtr<AUWDoor> PushDoor;
	TWeakObjectPtr<APawn> PreviousUser;
	TWeakObjectPtr<APawn> Holder;
	TWeakObjectPtr<APawn> Releaser;
	ECollisionResponse OriginalPawnResponse = ECR_Block;
	ERelease PendingRelease = ERelease::Free;
	double ReleaseZ = 0.;
	bool bSettled = false;
	uint8 StillSamples = 0;
	double LastImpact = -1.0;
};
