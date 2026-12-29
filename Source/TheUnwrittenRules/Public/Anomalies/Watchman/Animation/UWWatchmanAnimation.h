#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "UWWatchmanAnimation.generated.h"

UCLASS(Transient, Blueprintable)
class THEUNWRITTENRULES_API UUWWatchmanAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// 使用实际水平速度驱动现有全身走跑混合空间。
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Watchman")
	float Gait = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Watchman")
	float LocomotionRate = 1.f;

	// 在动画指定的落脚点播放一声带空间衰减的脚步。
	void PlayFootstep(bool bRunning, bool bRightFoot);

private:
	int32 LastStepIndex = INDEX_NONE;
};

UCLASS(meta=(DisplayName="Watchman Footstep"))
class THEUNWRITTENRULES_API UUWAnimNotify_WatchmanFootstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Footstep")
	bool bRunning = false;

	UPROPERTY(EditAnywhere, Category="Footstep")
	bool bRightFoot = false;

	// 将走跑动画的落脚通知传给当前巡夜人实例。
	virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};

UCLASS(meta=(DisplayName="Watchman Baton Impact"))
class THEUNWRITTENRULES_API UUWAnimNotify_WatchmanBaton : public UAnimNotify
{
	GENERATED_BODY()

public:
	// 将蒙太奇中美术指定的敲击帧发给当前 GAS 能力。
	virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
