#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GAS/Types/UWEffectGrant.h"
#include "Player/Abilities/UWInvestigatorAbilityGrant.h"
#include "UWInvestigatorDefinition.generated.h"

class USoundBase;

/** 声音传播与本地播放独立，音效列表留空仍能触发 AI 听觉。 */
USTRUCT(BlueprintType, meta=(DisplayName="移动音效配置"))
struct THEUNWRITTENRULES_API FUWMovementSound
{
	GENERATED_BODY()

	// 提供可序列化的声音配置初始值。
	FUWMovementSound() = default;
	// 分别指定违规强度、传播距离和本地播放音量。
	FUWMovementSound(float InLoudness, float InRange, float InVolume)
		: Loudness(InLoudness), Range(InRange), Volume(InVolume) {}

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="声音传播", meta=(DisplayName="怪异感知响度", ClampMin="0"))
	float Loudness = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="声音传播", meta=(DisplayName="声音传播上限", ClampMin="0", Units="cm"))
	float Range = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="音效", meta=(DisplayName="本地播放音量", ClampMin="0"))
	float Volume = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="音效", meta=(DisplayName="音效列表"))
	TArray<TObjectPtr<USoundBase>> Sounds;
};

struct FUWGrantValidation;

/** 调查员出生时的属性、能力和效果，运行状态由各角色的 ASC 独立管理。 */
UCLASS(BlueprintType, meta=(DisplayName="调查员配置"))
class THEUNWRITTENRULES_API UUWInvestigatorDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="体力", meta=(DisplayName="初始体力上限", ClampMin="1"))
	float InitialMaxStamina = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动", meta=(DisplayName="行走速度", ClampMin="1", Units="cm/s"))
	float WalkSpeed = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动", meta=(DisplayName="冲刺速度", ClampMin="1", Units="cm/s"))
	float SprintSpeed = 470.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动", meta=(DisplayName="蹲行速度", ClampMin="1", Units="cm/s"))
	float CrouchSpeed = 115.f;

	/** 冲刺时每秒消耗的体力点数。设为 0 可关闭冲刺消耗。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="体力", meta=(DisplayName="冲刺每秒消耗体力", ClampMin="0"))
	float StaminaConsumptionRate = 16.666666f;

	/** 恢复延迟结束后每秒恢复的体力点数。设为 0 可关闭自然恢复。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="体力", meta=(DisplayName="每秒恢复体力", ClampMin="0"))
	float StaminaRecoveryRate = 12.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="体力", meta=(DisplayName="体力恢复延迟", ClampMin="0", Units="s"))
	float RecoveryDelay = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="体力", meta=(DisplayName="恢复冲刺所需体力比例", ClampMin="0.01", ClampMax="1"))
	float SprintRestartFraction = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="行走脚步声"))
	FUWMovementSound WalkSound = FUWMovementSound(0.2f, 600.f, 0.4f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="冲刺脚步声"))
	FUWMovementSound SprintSound = FUWMovementSound(0.8f, 3200.f, 0.76f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="蹲行脚步声"))
	FUWMovementSound CrouchSound = FUWMovementSound(0.05f, 200.f, 0.22f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="翻越音效"))
	FUWMovementSound VaultSound = FUWMovementSound(0.7f, 1600.f, 0.65f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="重落地音效"))
	FUWMovementSound LandingSound = FUWMovementSound(1.f, 2500.f, 0.85f);

	/** 单独的高处落地阈值，避免把小台阶和翻越后胶囊的短距离下落视为二次违规。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="移动音效", meta=(DisplayName="重落地最低下落速度", ClampMin="0", Units="cm/s"))
	float LandingNoiseSpeed = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力与效果", meta=(DisplayName="初始能力", TitleProperty="Ability"))
	TArray<FUWInvestigatorAbilityGrant> InitialAbilities;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="能力与效果", meta=(DisplayName="初始效果", TitleProperty="Effect"))
	TArray<FUWEffectGrant> InitialEffects;

	// 在授予前检查初始属性、输入标签及能力和效果列表。
	void ValidateSetup(FUWGrantValidation& Issues) const;
#if WITH_EDITOR
	// 在内容浏览器中报告调查员配置错误。
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
