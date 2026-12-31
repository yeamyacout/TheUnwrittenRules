#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "UWWatchmanComponent.generated.h"

class AUWAnomalyCharacter;
class AUWPatrolRoute;
class AUWWatchmanEchoZone;
class UUWWatchmanDefinition;
class UStaticMeshComponent;
class UBlackboardComponent;
class USoundBase;
class UAnimMontage;

UENUM(BlueprintType)
enum class EUWWatchmanState : uint8
{
	Patrol,
	Listen,
	Alert,
	Hunt,
	Execute,
	Investigate UMETA(DisplayName="调查物品声源"),
	InvestigateListen UMETA(DisplayName="到达声源后静听")
};

/** 每个责任人独立计时。未实际敲棍前不能升级为追猎。 */
struct FUWWatchmanRecord
{
	FVector LastLocation = FVector::ZeroVector;
	double LastNoise = 0.0;
	double WarnedAt = -1.0;
	double Expiry = 0.0;
	bool bMarked = false;
};

UCLASS(ClassGroup=(Anomaly), meta=(BlueprintSpawnableComponent, DisplayName="Watchman Rule"))
class THEUNWRITTENRULES_API UUWWatchmanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 只在遗留警棍震动时启用逐帧更新。
	UUWWatchmanComponent();

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Watchman|Patrol")
	TObjectPtr<AUWPatrolRoute> PatrolRoute;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Watchman")
	EUWWatchmanState State = EUWWatchmanState::Patrol;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Watchman")
	int32 EchoCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Watchman")
	bool bPermanentlyDead = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Watchman")
	bool bReviving = false;

	// 由听觉回调提交责任人、发声位置与声音类型。
	void Hear(AActor* Source, const FVector& Location, float Loudness, FName NoiseTag);

	// 从受控角色取得巡夜人规则组件。
	UFUNCTION(BlueprintPure, Category="Watchman")
	static UUWWatchmanComponent* FindWatchman(const APawn* Pawn);

	// 由行为树服务周期更新目标和当前移动路径上的门。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	void Refresh();

	// 为行为树选择巡逻点，无路线时留在原地倾听。
	UFUNCTION(BlueprintCallable, Category="Watchman")
	bool ChoosePatrolStop();

	// 到达巡逻点后停止移动，暂时扩大听觉范围。
	UFUNCTION(BlueprintCallable, Category="Watchman")
	void StartListening();

	// 仅在行为树确认抵达物品声源后开始近距离静听。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	void ArriveAtImpact();

	// 结束本次静听或放弃不可达的落点。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	void AbandonImpact();

	// 从数据资产已授予的能力中启动指定动作。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Watchman")
	bool TryWatchmanAbility(FGameplayTag ActionTag);

	// 检查当前目标及动作所需的违规阶段。
	bool CanStart(bool bExecute) const;
	// 锁定本次动作的目标并返回动作蒙太奇。
	UAnimMontage* BeginAction(bool bExecute);
	// 核对实际被警棍扫中的目标，消耗本次接触或标记资格。
	bool ConsumeStrikeTarget(AActor* Target);
	// 记录本次警告并让同一区域内的回声产生反噬。
	void Knock();
	// 在动作正常结束或取消时解除锁定。
	void FinishAction();

protected:
	// 连接共享怪异、警棍与回声区事件。
	virtual void BeginPlay() override;
	// 离场时注销事件和计时器。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	// 在复活前让地面上的警棍震动。
	virtual void TickComponent(float DeltaTime, ELevelTick Type, FActorComponentTickFunction* TickFunction) override;

private:
	// 获取当前控制器所使用的黑板。
	UBlackboardComponent* Board() const;
	// 身体实际碰到调查员时，交给行为树优先发起一次挥棍。
	UFUNCTION()
	void OnBodyHit(UPrimitiveComponent* HitComponent, AActor* Other, UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse, const FHitResult& Hit);
	// 供就绪委托、静听计时器和即时事件单独更新目标。
	UFUNCTION()
	void RefreshMemory();
	// 更新记忆和黑板，复用本次碰撞回调刚验证的目标。
	void RefreshTargets(AActor* ValidatedContact);
	// 本次接触对象或仍有追猎标记的对象才可参与挥棍裁决。
	bool CanStrike(AActor* Target) const;
	// 记录可归责的声音，首次违规与警告后的重复违规共用同一套时限。
	bool RecordNoise(AActor* Source, const FVector& Location, double Now);
	// 仅在调查静听期间从附近的存活调查员中辨认呼吸。
	void ListenForBreathing(double Now);
	// 检查有效目标是否在指定近身距离内且没有遮挡。
	bool WithinReach(const AActor* Target, float Radius, double* OutDistanceSquared = nullptr) const;
	// 播放带距离衰减的警棍声音。
	void PlayBatonSound(USoundBase* Sound) const;
	// 收到一次真实的回声后尝试弱点处决。
	void ReceiveEcho();
	// 离开当前回声区后清空累计次数。
	UFUNCTION()
	void LeftZone(AActor* Pawn, AActor* Other);
	// 失去控制器时中止未完成动作并清除旧黑板目标。
	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);
	// 普通死亡留下警棍，自身反噬后永久失效。
	UFUNCTION()
	void Died(AActor* Killer);
	// 在警棍处生成新的巡夜人并继承路线和数据资产。
	void Revive();

	UPROPERTY(Transient)
	TObjectPtr<UUWWatchmanDefinition> Definition;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Baton;

	TMap<TWeakObjectPtr<AActor>, FUWWatchmanRecord> Records;
	TOptional<FVector> ImpactLocation;
	TWeakObjectPtr<AActor> FocusTarget;
	TWeakObjectPtr<AActor> ContactTarget;
	TWeakObjectPtr<AUWWatchmanEchoZone> EchoZone;
	FTimerHandle ListenTimer;
	FTimerHandle EchoTimer;
	FTimerHandle RevivalTimer;
	double DeathTime = 0;
	FVector BatonRest = FVector::ZeroVector;
	double NextPatrolRefresh = 0.;
	float PatrolInterval = 0.f;
	bool bActing = false;
	int32 Cursor = 0;
};
