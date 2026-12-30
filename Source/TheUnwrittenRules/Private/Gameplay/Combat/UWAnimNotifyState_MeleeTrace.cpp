#include "Gameplay/Combat/UWAnimNotifyState_MeleeTrace.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Gameplay/Combat/UWMeleeTraceComponent.h"

namespace
{
	// 仅在权威游戏世界取当前角色的组件，跳过编辑器动画预览。
	UUWMeleeTraceComponent* GetMeleeTrace(USkeletalMeshComponent* Mesh)
	{
		AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
		const UWorld* World = IsValid(Owner) ? Owner->GetWorld() : nullptr;
		return World && World->IsGameWorld() && Owner->HasAuthority()
			? Owner->FindComponentByClass<UUWMeleeTraceComponent>() : nullptr;
	}
}

// 在攻击区间起点记录武器姿势。
void UUWAnimNotifyState_MeleeTrace::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	if (auto* Trace = GetMeleeTrace(Mesh))
	{
		Trace->BeginTrace(Mesh);
	}
}

// 跟随动画姿势采样，区间之外没有组件 Tick。
void UUWAnimNotifyState_MeleeTrace::NotifyTick(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	if (auto* Trace = GetMeleeTrace(Mesh))
	{
		Trace->TraceFrame(Mesh);
	}
}

// 离开攻击区间时结束检测。
void UUWAnimNotifyState_MeleeTrace::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (auto* Trace = GetMeleeTrace(Mesh))
	{
		Trace->EndTrace();
	}
}
