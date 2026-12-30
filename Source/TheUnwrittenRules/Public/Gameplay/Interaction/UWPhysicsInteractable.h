#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "UWPhysicsInteractable.generated.h"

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
	// 开始持有，清空上一次落地的责任人。
	void GrabbedBy(APawn* User);
	// 按释放方式处理角色碰撞，记录松手者供特殊投掷事件使用。
	void ReleasedBy(APawn* User, bool bThrown);

	// 在首次有效投掷碰撞时通知物品蓝图，可由特殊遗物检查其专属弱点。
	UFUNCTION(BlueprintImplementableEvent, Category="Interaction", meta=(DisplayName="投掷命中"))
	void OnThrownImpact(APawn* Thrower, AActor* HitActor, const FHitResult& Hit);

protected:
	// 读取物品的质量并订阅物理碰撞。
	virtual void BeginPlay() override;

private:
	// 限制外物传入的反弹速度，不改变重力下落和静态地面碰撞。
	void LimitDeflection();

	// 按冲量和间隔过滤连续接触，为每次有效弹跳广播声音。
	UFUNCTION()
	void OnImpact(UPrimitiveComponent* HitComponent, AActor* Other, UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse, const FHitResult& Hit);

	// 短时观察初次落地或松手后的物理状态。
	void WatchMotion();
	// 让落稳的物品停止模拟，保留交互查询。
	void Settle();
	// 等角色离开物品内部后恢复阻挡。
	void RestoreBlocking();
	// 等离开持有者胶囊再恢复碰撞，在物体停稳时解除旧归属。
	void CheckRelease();

	FTimerHandle ReleaseTimer;
	TWeakObjectPtr<APawn> PreviousUser;
	TWeakObjectPtr<APawn> Holder;
	TWeakObjectPtr<APawn> Releaser;
	ECollisionResponse OriginalPawnResponse = ECR_Block;
	bool bThrowImpactPending = false;
	bool bSettled = false;
	uint8 StillSamples = 0;
	double LastImpact = -1.0;
};
