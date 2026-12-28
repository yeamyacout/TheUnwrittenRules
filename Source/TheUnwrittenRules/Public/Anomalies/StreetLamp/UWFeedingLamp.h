#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UWFeedingLamp.generated.h"

class AUWInvestigatorCharacter;
class UAudioComponent;
class UBlackboardComponent;
class UBoxComponent;
class UPointLightComponent;
class USpotLightComponent;
class USoundBase;
class UStaticMeshComponent;
class UUWFeedingLampAbility;

UENUM(BlueprintType)
enum class EUWLampPhase : uint8
{
	Lit,
	Warning,
	Blackout
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUWLampPhaseChanged, EUWLampPhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUWLampConsumed, AUWInvestigatorCharacter*, Investigator);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FUWLampReading, UBlackboardComponent*, Board,
	AUWInvestigatorCharacter*, Investigator, EUWLampPhase, CurrentPhase, float, BlackoutSeconds);

/** Lamp-only perception and presentation. BP_FeedingLamp owns the geometry and all GAS configuration. */
UCLASS(ClassGroup=(Anomaly), meta=(BlueprintSpawnableComponent, DisplayName="Feeding Lamp"))
class THEUNWRITTENRULES_API UUWFeedingLamp : public UActorComponent
{
	GENERATED_BODY()

public:
	// 设置路灯按需在物理更新后检测光圈。
	UUWFeedingLamp();
	// 刷新光圈检测并在预警期间控制灯光闪烁。
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	// 绑定灯具组件，并按光圈半径调整感应范围和灯光锥角。
	/** Connect the lamp's actual Blueprint components from the construction script. */
	UFUNCTION(BlueprintCallable, Category="Lamp|Presentation")
	void ConfigureFixture(UStaticMeshComponent* LampMesh, UBoxComponent* Sensor,
		USpotLightComponent* LightPool, UPointLightComponent* Glow, UAudioComponent* Audio);

	UPROPERTY(BlueprintAssignable, Category="Lamp|Perception")
	FUWLampReading OnReadingChanged;

	// 从已授予的能力中查找吞噬能力类。
	/** Resolve the lamp action from the owner's GAS grants, independent of list position. */
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	TSubclassOf<UUWFeedingLampAbility> GetFeedingAbility() const;

	// 在指定对象上查找食人路灯组件。
	/** Typed lookup for the behavior tree and the ability graph. */
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	static UUWFeedingLamp* FindLamp(const AActor* Actor);

	// 检查此刻是否有调查员位于光圈内。
	/** The tree may run one frame after a blackboard notification. */
	UFUNCTION(BlueprintPure, Category="Lamp|Perception")
	bool HasInvestigatorInLight() const;

	// 重新采样并返回当前光圈内的调查员列表。
	/** Take a new sample at the deadline. Never use the blackboard's last target as a victim. */
	UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="Lamp|Rule")
	TArray<AUWInvestigatorCharacter*> SnapshotLightPool() const;

	// 开始新一轮预警并返回轮次编号。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	int32 StartWarning(float Seconds);

	// 核对当前预警轮次后熄灯并通知阶段变化。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	bool CutPower(int32 ExpectedCycle);

	// 仅在本轮熄灯仍有效时结算调查员死亡。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Rule")
	void ConsumeInvestigator(AUWInvestigatorCharacter* Investigator, int32 ExpectedCycle);

	// 恢复常亮状态并重新检测灯下目标。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	void Relight();

	// 判断指定位置是否处于灯下的有效高度和半径内。
	// Camera motion, mesh offsets and capsule radius never affect the rule.
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	bool IsInLightPool(FVector Location) const;

	UPROPERTY(BlueprintAssignable, Category="Lamp|Events")
	FUWLampPhaseChanged OnPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category="Lamp|Events")
	FUWLampConsumed OnInvestigatorConsumed;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Lamp|Rule")
	EUWLampPhase Phase = EUWLampPhase::Lit;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Lamp|Rule")
	int32 CycleNumber = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lamp|Rule", meta=(ClampMin="100", ClampMax="400", Units="cm"))
	float Radius = 300.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UStaticMeshComponent> Fixture;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UPointLightComponent> Halo;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UAudioComponent> Filament;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> WarningSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> CutoutSound;

protected:
	// 初始化灯光并绑定调查员进入和控制器切换事件。
	virtual void BeginPlay() override;
	// 解除路灯事件监听并停止检测和音效。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UBoxComponent> Proximity;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation", meta=(ClampMin="0"))
	float BeamCandelas = 2050.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	FLinearColor LitTint = FLinearColor(1.f, .50f, .125f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	FLinearColor WarningTint = FLinearColor(1.f, .083f, .019f);

	// A faint reflection remains visible on stone when the player walks beneath the lantern.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation", meta=(ClampMin="0"))
	float WarningSpillCandelas = 540.f;

private:
	// 调查员靠近时唤醒路灯的光圈检测。
	UFUNCTION()
	void WakeForPawn(AActor* Overlapped, AActor* Other);

	// 切换控制器时取消吞噬并重置黑板缓存。
	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);

	// 检查灯具、感应区、光源和音频组件是否齐全。
	bool HasFixture() const;
	// 调整主光、光晕和灯具材质的发光强度与颜色。
	void SetOutput(const FLinearColor& Tint, float Strength);
	// 目标、阶段或黑板变化时通知蓝图更新黑板。
	void PublishReading(AUWInvestigatorCharacter* Investigator);
	// 更新光圈内的目标，并决定是否继续逐帧检测。
	void RefreshReading();
	// 播放路灯音效并按指定时长调整音高。
	void PlayCue(USoundBase* Sound, float Duration = 0.f);
	// 收集光圈内的有效调查员，并返回感应区内是否还有候选人。
	bool CollectOccupants(TArray<AUWInvestigatorCharacter*>& Out) const;

	TWeakObjectPtr<UBlackboardComponent> LastBoard;
	TWeakObjectPtr<AUWInvestigatorCharacter> LastInvestigator;
	EUWLampPhase LastPhase = EUWLampPhase::Lit;
	double WarningStart = 0.0;
	float WarningDuration = 0.f;
	bool bEndingPlay = false;
};
