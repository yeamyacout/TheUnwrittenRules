#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "UWWatchmanDefinition.generated.h"

class USoundBase;
class USoundAttenuation;
class UAnimMontage;

/** 声音传播上限由声源决定，听觉范围与违规门槛由巡夜人决定。 */
UCLASS(BlueprintType, meta=(DisplayName="无眼巡夜人配置"))
class THEUNWRITTENRULES_API UUWWatchmanDefinition : public UUWAnomalyDefinition
{
	GENERATED_BODY()

public:
	// 检查行动参数范围以及警告、处决能力的授予配置。
	virtual void ValidateSetup(FUWGrantValidation& Issues) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="巡逻听觉半径", ClampMin="0.01", Units="cm"))
	float HearingRadius = 2800.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="移动怪异|性能", meta=(DisplayName="中距离巡逻刷新间隔", ClampMin="0.1", Units="s"))
	float MediumRefreshInterval = .3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="移动怪异|性能", meta=(DisplayName="远距离巡逻刷新间隔", ClampMin="0.1", Units="s"))
	float FarRefreshInterval = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="静听、警戒与追猎听觉半径", ClampMin="0.01", Units="cm"))
	float ListeningRadius = 3600.0f;

	/** 调查员普通步行的警告半径，设为零可关闭。实际距离还受脚步传播上限约束。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="调查员行走脚步听觉半径", ClampMin="0", Units="cm"))
	float WalkHearingRadius = 400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="违规响度阈值", ClampMin="0.01"))
	float NoiseThreshold = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="重复声音合并间隔", ClampMin="0.01", Units="s"))
	float MergeInterval = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="警告后宽限时间", ClampMin="0.01", Units="s"))
	float WarningGrace = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="警告记录有效期", ClampMin="0.01", Units="s"))
	float WarningWindow = 9.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="失去线索后追踪时长", ClampMin="0.01", Units="s"))
	float LoseTrailAfter = 8.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="近身呼吸感知半径", ClampMin="0.01", Units="cm"))
	float BreathRadius = 320.0f;

	/** 仅在到达物品声源后的静听期内生效，站立和蹲伏均可被听见。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|听觉", meta=(DisplayName="调查静听呼吸半径", ClampMin="0.01", Units="cm"))
	float InvestigationBreathRadius = 200.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|移动", meta=(DisplayName="巡逻速度", ClampMin="0.01", Units="cm/s"))
	float PatrolSpeed = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|移动", meta=(DisplayName="警戒移动速度", ClampMin="0.01", Units="cm/s"))
	float AlertSpeed = 390.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|移动", meta=(DisplayName="追猎速度", ClampMin="0.01", Units="cm/s"))
	float HuntSpeed = 620.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|移动", meta=(DisplayName="最短静听时间", ClampMin="0.01", Units="s"))
	float ListenMin = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|移动", meta=(DisplayName="最长静听时间", ClampMin="0.01", Units="s"))
	float ListenMax = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|战斗", meta=(DisplayName="挥棍起手半径", ClampMin="0.01", Units="cm"))
	float SwingRadius = 115.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|回声", meta=(DisplayName="回声延迟", ClampMin="0.01", Units="s"))
	float EchoDelay = 0.33f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|复活", meta=(DisplayName="唤醒所需最低响度", ClampMin="0.01"))
	float WakeThreshold = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|复活", meta=(DisplayName="唤醒半径", ClampMin="0.01", Units="cm"))
	float WakeRadius = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|复活", meta=(DisplayName="复活延迟", ClampMin="0.01", Units="s"))
	float RevivalDelay = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="警棍声响度", ClampMin="0.01"))
	float BatonLoudness = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="警棍声传播上限", ClampMin="1", Units="cm"))
	float BatonRange = 2800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="警棍音效衰减设置"))
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="敲棍警告音效"))
	TObjectPtr<USoundBase> KnockSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="回声音效"))
	TObjectPtr<USoundBase> EchoSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="挥棍音效"))
	TObjectPtr<USoundBase> SwingSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|音效", meta=(DisplayName="警棍震动音效"))
	TObjectPtr<USoundBase> RattleSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|脚步声", meta=(DisplayName="脚步声衰减设置"))
	TObjectPtr<USoundAttenuation> FootstepAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|脚步声", meta=(DisplayName="行走脚步音效列表"))
	TArray<TObjectPtr<USoundBase>> WalkFootsteps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|脚步声", meta=(DisplayName="奔跑脚步音效列表"))
	TArray<TObjectPtr<USoundBase>> RunFootsteps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|脚步声", meta=(DisplayName="行走脚步音量", ClampMin="0"))
	float WalkVolume = .68f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|脚步声", meta=(DisplayName="奔跑脚步音量", ClampMin="0"))
	float RunVolume = .95f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|动画", meta=(DisplayName="警告动画蒙太奇"))
	TObjectPtr<UAnimMontage> WarningMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="无眼巡夜人|动画", meta=(DisplayName="处决动画蒙太奇"))
	TObjectPtr<UAnimMontage> ExecutionMontage;
};
