#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "UWInvestigatorFootsteps.generated.h"

class USoundBase;
struct FUWMovementSound;

UCLASS(meta=(DisplayName="Investigator Footstep"))
class THEUNWRITTENRULES_API UUWAnimNotify_InvestigatorFootstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Footstep")
	bool bRightFoot = false;

	// 在动画时间轴上标明落地的左右脚。
	virtual FString GetNotifyName_Implementation() const override;
	// 仅由调查员的世界网格转发落脚通知。
	virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};

/** 统一处理调查员脚步、翻越和重落地的音效与听觉事件。 */
UCLASS(ClassGroup=(Movement), meta=(DisplayName="Investigator Footsteps"))
class THEUNWRITTENRULES_API UUWInvestigatorFootsteps : public UActorComponent
{
	GENERATED_BODY()

public:
	// 根据当前步态播放落脚声并上报落脚位置。
	void OnFootstep(bool bRightFoot);

protected:
	// 监听翻越完成和角色着地。
	virtual void BeginPlay() override;
	// 角色离场时解除所有监听。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 只在翻越完整结束时上报一次翻越声。
	void OnVaultEnded(bool bInterrupted);
	// 仅在落地前下坠速度足够大时上报重落地声。
	UFUNCTION()
	void OnLanded(const FHitResult& Hit);
	// 同时触发独立的本地音效和游戏听觉事件。
	void Emit(const FUWMovementSound& Sound, FGameplayTag Tag, FVector Location);

	TWeakObjectPtr<USoundBase> LastClip;
	double NextStepTime = 0.0;
};
