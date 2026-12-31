#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UWDoorDefinition.generated.h"

class UStaticMesh;
class USoundBase;
class USoundAttenuation;

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWDoorSound
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="音效"))
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="播放音量", ClampMin="0"))
	float Volume = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="AI 听觉响度", ClampMin="0"))
	float Loudness = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="AI 传播半径", Units="cm", ClampMin="0"))
	float Range = 1200.f;
};

UCLASS(BlueprintType, meta=(DisplayName="门交互配置"))
class THEUNWRITTENRULES_API UUWDoorDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="开合", meta=(DisplayName="长按判定时间", ClampMin="0.05", Units="s"))
	float HoldSeconds = .25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="开合", meta=(DisplayName="最大开启角度", ClampMin="85", ClampMax="135", Units="deg"))
	float OpenAngle = 105.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="开合", meta=(DisplayName="慢开关角速度（度/秒）", ClampMin="1"))
	float SlowSpeed = 32.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="开合", meta=(DisplayName="快开关角速度（度/秒）", ClampMin="1"))
	float FastSpeed = 165.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="推动", meta=(DisplayName="慢开关推动力", ClampMin="0"))
	float SlowPushStrength = 15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="推动", meta=(DisplayName="快开关推动力", ClampMin="0"))
	float FastPushStrength = 50.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="关门透声比例", ClampMin="0", ClampMax="1"))
	float ClosedTransmission = .2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="声音衰减"))
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="慢开关门"))
	FUWDoorSound Slow;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="快开关门"))
	FUWDoorSound Fast;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="门板撞击"))
	FUWDoorSound Impact;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="敲门"))
	FUWDoorSound Knock;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="声音", meta=(DisplayName="门锁反馈"))
	FUWDoorSound Locked;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="门栓底座"))
	TObjectPtr<UStaticMesh> BoltBaseMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="滑栓"))
	TObjectPtr<UStaticMesh> BoltSlideMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="门框栓孔"))
	TObjectPtr<UStaticMesh> BoltKeeperMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="滑动时长", Units="s", ClampMin="0.05"))
	float BoltDuration = .25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="上锁"))
	FUWDoorSound BoltLock;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="门栓", meta=(DisplayName="解锁"))
	FUWDoorSound BoltUnlock;
};
