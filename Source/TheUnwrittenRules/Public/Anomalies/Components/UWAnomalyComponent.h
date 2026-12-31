#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "GameplayTagContainer.h"
#include "UWAnomalyComponent.generated.h"

class UAbilitySystemComponent;
class UBehaviorTree;
class UUWAnomalyDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUWAnomalyReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUWAnomalyDeath, AActor*, Killer);

/** Owns the grants for a single pawn lifetime. Repossession restarts AI only. */
UCLASS(ClassGroup=(Anomaly))
class THEUNWRITTENRULES_API UUWAnomalyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 关闭共享组件的逐帧更新。
	UUWAnomalyComponent();

	// 从数据资产初始化属性、能力、效果和行为树。
	UFUNCTION(BlueprintCallable, Category="Anomaly")
	void InitializeAnomaly(UUWAnomalyDefinition* Definition);

	// 解除控制器监听并回收本组件授予的能力、效果和标签。
	void ShutdownAnomaly();

	/** Bind during BeginPlay to observe initialized attributes, grants, effects and AI. */
	UPROPERTY(BlueprintAssignable, Category="Anomaly")
	FUWAnomalyReady OnAnomalyReady;

	/** 停止行为和能力后通知蓝图，自行决定保留遗骸或销毁。 */
	UPROPERTY(BlueprintAssignable, Category="Anomaly|Conflict")
	FUWAnomalyDeath OnAnomalyDeath;

	// 读取本实例是否已经死亡。
	UFUNCTION(BlueprintPure, Category="Anomaly|Conflict")
	bool IsAnomalyDead() const { return bDead; }

	// 临时失去控制器不应使已初始化的怪异免疫攻击。
	bool CanParticipateInConflict() const { return bGASReady && !bDead; }

	// 判断怪异是否已完成初始化。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	bool IsAnomalyReady() const { return bReady; }

	// 读取效果生效后的怪异等级。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetAnomalyLevel() const;

	// 为攻击、警告和追猎等关键动作立即保留全速更新。
	void SetCriticalActivity(bool bActive);
	// 返回当前移动怪异的实际重要性，关键活动覆盖距离分档。
	float GetActivitySignificance() const { return bCriticalActivity ? 1.f : DistanceSignificance; }
	// 在初始化时将关键脚步通知的可听半径纳入全速范围。
	void ProtectAnimationRange(float Radius) { FullRateRadius = FMath::Max(FullRateRadius, Radius); }

private:
	friend struct FUWAnomalyConflictResolver;
	friend class UUWAnomalySignificance;

	// 在移动型怪异初始化后注册距离评分，固定怪异仍由碰撞事件唤醒。
	void RegisterSignificance(const UUWAnomalyDefinition& Definition);
	// 死亡或卸载时解除引擎对实例的引用。
	void UnregisterSignificance();

	FVector SampleLocation = FVector::ZeroVector;
	float FullRateRadius = 0.f;
	float MediumRateRadius = 0.f;
	float DistanceSignificance = 1.f;
	bool bRecentlyVisible = false;
	bool bCriticalActivity = false;

	// 仅允许裁决器确认死亡，停止行为、能力和碰撞并广播一次。
	bool Die(AActor* Killer);

	bool bCounterKill = true;
	bool bIndestructible = false;
	bool bDead = false;

	// 刷新能力关联信息，等新控制器接管后再启动行为树。
	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);
	// 让当前 AI 控制器运行配置的行为树。
	void StartBehavior();

	UPROPERTY(Transient)
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(Transient)
	TObjectPtr<UBehaviorTree> BehaviorTree;

	FUWGrantedHandles Grants;
	FGameplayTag Disposition;
	FTimerHandle PendingBehavior;
	bool bGASReady = false;
	bool bReady = false;
	bool bAnnouncedReady = false;
};
