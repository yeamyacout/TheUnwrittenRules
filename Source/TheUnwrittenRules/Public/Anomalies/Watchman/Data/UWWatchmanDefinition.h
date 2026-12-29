#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "UWWatchmanDefinition.generated.h"

class USoundBase;
class USoundAttenuation;
class UAnimMontage;

/** 声音传播上限由声源决定，听觉范围与违规门槛由巡夜人决定。 */
UCLASS(BlueprintType)
class THEUNWRITTENRULES_API UUWWatchmanDefinition : public UUWAnomalyDefinition
{
	GENERATED_BODY()

public:
	// 检查行动参数范围以及警告、处决能力的授予配置。
	virtual void ValidateSetup(FUWGrantValidation& Issues) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="cm"))
	float HearingRadius = 2800.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="cm"))
	float ListeningRadius = 3600.0f;

	/** 调查员普通步行的警告半径，设为零可关闭。实际距离还受脚步传播上限约束。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0", Units="cm"))
	float WalkHearingRadius = 400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01"))
	float NoiseThreshold = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="s"))
	float MergeInterval = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="s"))
	float WarningGrace = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="s"))
	float WarningWindow = 9.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="s"))
	float LoseTrailAfter = 8.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Hearing", meta=(ClampMin="0.01", Units="cm"))
	float BreathRadius = 320.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Movement", meta=(ClampMin="0.01", Units="cm/s"))
	float PatrolSpeed = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Movement", meta=(ClampMin="0.01", Units="cm/s"))
	float AlertSpeed = 390.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Movement", meta=(ClampMin="0.01", Units="cm/s"))
	float HuntSpeed = 620.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Movement", meta=(ClampMin="0.01", Units="s"))
	float ListenMin = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Movement", meta=(ClampMin="0.01", Units="s"))
	float ListenMax = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Combat", meta=(ClampMin="0.01", Units="cm"))
	float SwingRadius = 115.0f;

	/** 挥棍时伸臂增加有效距离，命中帧仍须检查遮挡和距离。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Combat", meta=(ClampMin="0.01", Units="cm"))
	float ExecuteRadius = 165.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Echo", meta=(ClampMin="0.01", Units="s"))
	float EchoDelay = 0.33f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Revival", meta=(ClampMin="0.01"))
	float WakeThreshold = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Revival", meta=(ClampMin="0.01", Units="cm"))
	float WakeRadius = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Revival", meta=(ClampMin="0.01", Units="s"))
	float RevivalDelay = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio", meta=(ClampMin="0.01"))
	float BatonLoudness = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio", meta=(ClampMin="1", Units="cm"))
	float BatonRange = 2800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio")
	TObjectPtr<USoundBase> KnockSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio")
	TObjectPtr<USoundBase> EchoSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio")
	TObjectPtr<USoundBase> SwingSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Audio")
	TObjectPtr<USoundBase> RattleSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Footsteps")
	TObjectPtr<USoundAttenuation> FootstepAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Footsteps")
	TArray<TObjectPtr<USoundBase>> WalkFootsteps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Footsteps")
	TArray<TObjectPtr<USoundBase>> RunFootsteps;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Footsteps", meta=(ClampMin="0"))
	float WalkVolume = .68f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Footsteps", meta=(ClampMin="0"))
	float RunVolume = .95f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Animation")
	TObjectPtr<UAnimMontage> WarningMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Watchman|Animation")
	TObjectPtr<UAnimMontage> ExecutionMontage;
};
