#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "GameplayTagContainer.h"
#include "UWDoor.generated.h"

class AUWPhysicsInteractable;
class UBoxComponent;
class UStaticMeshComponent;
class UUWDoorBoltComponent;
class UAudioComponent;
class UUWDoorDefinition;
struct FUWDoorSound;

UENUM(BlueprintType)
enum class EUWDoorLockType : uint8
{
	InsideBolt UMETA(DisplayName="内侧门栓"),
	None UMETA(DisplayName="无锁"),
	External UMETA(DisplayName="外部控制")
};

// 寻路方只需要知道能否通过、是否要等，或是否需要另找路线。
enum class EUWDoorPassageResult : uint8
{
	Passable,
	Waiting,
	Blocked
};

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWDoor : public AActor, public IUWInteractable
{
	GENERATED_BODY()

public:
	// 建立以门轴底部为原点的活动门板和固定门洞。
	AUWDoor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<USceneComponent> Hinge;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UBoxComponent> Panel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UBoxComponent> Opening;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UStaticMeshComponent> BoltBase;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UStaticMeshComponent> BoltSlide;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UStaticMeshComponent> BoltKeeper;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="门")
	TObjectPtr<UUWDoorBoltComponent> BoltInteraction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门", meta=(DisplayName="门配置"))
	TObjectPtr<UUWDoorDefinition> Definition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="门", meta=(DisplayName="门锁类型"))
	EUWDoorLockType LockType = EUWDoorLockType::InsideBolt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="门", meta=(DisplayName="门栓在反面", EditCondition="LockType == EUWDoorLockType::InsideBolt"))
	bool bReverseBoltSide = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="门", meta=(DisplayName="已上锁", EditCondition="LockType != EUWDoorLockType::None"))
	bool bLocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="门", meta=(DisplayName="反向开启"))
	bool bReverseSwing = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="门", meta=(DisplayName="初始开启角度", ClampMin="0", Units="deg"))
	float InitialAngle = 0.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="门", meta=(DisplayName="当前开启角度"))
	float Angle = 0.f;

	// 在编辑器预览初始开启角度。
	virtual void OnConstruction(const FTransform& Transform) override;
	// 查询门当前可执行的操作。
	virtual FUWInteractionOption QueryInteraction_Implementation(APawn* User) const override;
	// 锁定操作者，等候短按或长按判定。
	virtual bool BeginInteraction_Implementation(APawn* User) override;
	// 长按达到阈值后启动慢开关。
	virtual void UpdateInteraction_Implementation(APawn* User, float Progress) override;
	// 短按触发自动开关，长按松手立即停止。
	virtual void CompleteInteraction_Implementation(APawn* User) override;
	// 被打断时清除操作，禁止误触发短按。
	virtual void CancelInteraction_Implementation(APawn* User) override;
	// 将通用次要交互交给门的敲击逻辑。
	virtual bool SecondaryInteraction_Implementation(APawn* User) override;
	// 在门板上敲击一次。
	UFUNCTION(BlueprintCallable, Category="门")
	bool Knock(APawn* User);
	// 修改门锁状态，锁定时打断移动。
	UFUNCTION(BlueprintCallable, Category="门")
	void SetLocked(bool bNewLocked);
	// 判断门栓是否能由内侧的调查员操作。
	bool CanUseBolt(const APawn* User) const;
	// 从内侧拨动门栓，只接受合法的调查员交互。
	void ToggleBolt(APawn* User);
	// 统一处理怪异的通行请求，在门可操作时主动开门。
	EUWDoorPassageResult RequestPassage(APawn* User);
	// 判断门扇是否让出了足够的通道。
	UFUNCTION(BlueprintPure, Category="门")
	bool IsPassable() const { return Angle >= 78.f; }
	// 查询门锁状态。
	bool IsLocked() const { return bLocked; }
	// 查询门是否正在转动。
	bool IsMoving() const { return Speed > 0.f; }
	// 返回固定门洞中心。
	FVector GetDoorwayCenter() const;
	// 返回门洞净宽。
	float GetDoorWidth() const;
	// 计算当前角度下的门洞透声比例。
	float Transmission() const;

private:
	// 已保存到关卡里的门也需要恢复运行时角度和下次操作方向。
	virtual void BeginPlay() override;
	// 离开关卡时关闭附着在家具上的循环音。
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	// 根据实例属性重置初始开合状态。
	void ResetToInitialAngle();
	// 只有空闲且已配置的门才能开始一次新的操作。
	bool CanStartInteraction() const;
	// 将门栓滑到对应位置，0 表示完全收回。
	void PlaceBolt(float Alpha);
	// 按小角度逐步检查碰撞并转动门板。
	virtual void Tick(float DeltaSeconds) override;
	// 选择方向和速度，播放相应开合声。
	void StartMotion(bool bOpen, bool bSlow, float Strength, APawn* AIUser = nullptr);
	// 停止转动并淡出未播完的门轴声。
	void StopMotion();
	// 应用当前门角度并更新门板变换。
	void ApplyAngle(float NewAngle);
	// 用相同的碰撞和阻力规则预判怪异是否可以推开门。
	bool CanPushOpen(float Strength) const;
	// 在当前帧可用时间内分步推动门扇和物品。
	void AdvancePanel(float DeltaSeconds);
	// 有实际位移时更新摩擦声和听觉广播。
	void UpdateScrape(AUWPhysicsInteractable& Item, float SlideSpeed);
	// 拖动结束时立即淡出循环声。
	void StopScrape();
	// 在门把手附近播放声音并按门的身份广播。
	void Emit(const FUWDoorSound& Sound, FGameplayTag Tag, float Strength = 1.f, bool bMovingSound = false);

	TWeakObjectPtr<APawn> OperatorPawn;
	TWeakObjectPtr<UAudioComponent> SwingAudio;
	TWeakObjectPtr<AUWPhysicsInteractable> ScrapingItem;
	TWeakObjectPtr<UAudioComponent> ScrapeAudio;
	double NextScrapeNoise = 0.;
	double LastSlide = 0.;
	float PushStrength = 0.f;
	float StalledTime = 0.f;
	float LandingWait = 0.f;
	double RetryPushAfter = 0.;
	float Speed = 0.f;
	float BoltTimeLeft = 0.f;
	bool bOpening = true;
	bool bOpenNext = true;
	bool bHeld = false;
	bool bAI = false;
	double NextKnock = 0.;
};
