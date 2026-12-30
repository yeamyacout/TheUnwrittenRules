#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "UWAnimNotifyState_MeleeTrace.generated.h"

/** 仅标记有效攻击区间，运行时的采样状态由各自角色的组件保存。 */
UCLASS(meta=(DisplayName="近战轨迹检测"))
class THEUNWRITTENRULES_API UUWAnimNotifyState_MeleeTrace : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	// 在攻击区间起点记录武器姿势。
	virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;
	// 每次动画更新时检测武器扫过的区域。
	virtual void NotifyTick(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float FrameDeltaTime,
		const FAnimNotifyEventReference& EventReference) override;
	// 离开攻击区间时结束检测。
	virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
