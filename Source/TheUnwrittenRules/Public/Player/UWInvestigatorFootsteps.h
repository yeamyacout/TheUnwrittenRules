#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "UWInvestigatorFootsteps.generated.h"

class USoundBase;
struct FUWMovementSound;

/** 只读取世界全身网格的接地姿势，避免第一人称复制姿势重复上报。 */
UCLASS(ClassGroup=(Movement), meta=(DisplayName="Investigator Footsteps"))
class THEUNWRITTENRULES_API UUWInvestigatorFootsteps : public UActorComponent
{
	GENERATED_BODY()

protected:
	// 监听脚部骨骼、翻越完成和角色着地，无需额外 Tick。
	virtual void BeginPlay() override;
	// 角色离场时解除所有监听。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 动画与 IK 求值结束后判定本帧是否有脚掌着地。
	void OnPoseFinalized();
	// 只在翻越完整结束时上报一次翻越声。
	void OnVaultEnded(bool bInterrupted);
	// 仅在落地前下坠速度足够大时上报重落地声。
	UFUNCTION()
	void OnLanded(const FHitResult& Hit);
	// 同时触发独立的本地音效和游戏听觉事件。
	void Emit(const FUWMovementSound& Sound, FGameplayTag Tag, FVector Location);

	FDelegateHandle PoseHandle;
	TWeakObjectPtr<USoundBase> LastClip;
	bool bFootRaised[2]{};
	double NextStepTime = 0.0;
};
