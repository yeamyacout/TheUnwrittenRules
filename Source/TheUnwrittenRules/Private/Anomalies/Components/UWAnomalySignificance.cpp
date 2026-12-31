#include "UWAnomalySignificance.h"

#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SignificanceManager.h"
#include "TimerManager.h"

namespace
{
	const FName MobileAnomalyTag(TEXT("UW.MobileAnomaly"));
}

// 每个世界只启动一个低频定时器，避免每只怪异逐帧计算距离。
void UUWAnomalySignificance::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	World.GetTimerManager().SetTimer(ViewTimer, this, &ThisClass::UpdateView, .2f, true);
}

// 世界销毁前清理采样定时器。
void UUWAnomalySignificance::Deinitialize()
{
	GetWorld()->GetTimerManager().ClearTimer(ViewTimer);
	Super::Deinitialize();
}

// 在游戏线程读取视角、位置和最近渲染状态，工作线程只读取快照。
void UUWAnomalySignificance::UpdateView()
{
	auto* World = GetWorld();
	auto* Manager = USignificanceManager::Get(World);
	auto* PC = World->GetFirstPlayerController();
	if (!Manager || !PC) return;
	const auto& Objects = Manager->GetManagedObjects(MobileAnomalyTag);
	if (Objects.IsEmpty()) return;
	TRACE_CPUPROFILER_EVENT_SCOPE(UW_UpdateAnomalySignificance);
	for (const auto* Info : Objects)
	{
		auto* Component = CastChecked<UUWAnomalyComponent>(Info->GetObject());
		const auto* Body = Component->GetOwner<AUWAnomalyCharacter>();
		Component->SampleLocation = Body->GetActorLocation();
		Component->bRecentlyVisible = Body->GetMesh()->WasRecentlyRendered(.25f);
	}
	FVector Location;
	FRotator Rotation;
	PC->GetPlayerViewPoint(Location, Rotation);
	const FTransform View(Rotation, Location);
	Manager->Update(MakeArrayView(&View, 1));
}

// 距离和可见性决定巡逻精度，顺序回调只在游戏线程改变动画预算。
void UUWAnomalyComponent::RegisterSignificance(const UUWAnomalyDefinition& Definition)
{
	auto* Body = GetOwner<AUWAnomalyCharacter>();
	auto* Manager = USignificanceManager::Get(GetWorld());
	if (!Body || !Manager) return;
	ProtectAnimationRange(Definition.FullRateDistance);
	MediumRateRadius = Definition.MediumRateDistance;
	SampleLocation = Body->GetActorLocation();

	// 只读数值，避免在引擎并行评分时访问场景组件。
	auto Score = [this](USignificanceManager::FManagedObjectInfo*, const FTransform& View)
	{
		const double DistSq = FVector::DistSquared(SampleLocation, View.GetLocation());
		if (DistSq <= FMath::Square(FullRateRadius)) return 1.f;
		return bRecentlyVisible || DistSq <= FMath::Square(MediumRateRadius) ? .55f : .2f;
	};
	// 只在档位改变时写入骨骼组件，行为状态可立即覆盖距离结果。
	auto Apply = [this, Body](USignificanceManager::FManagedObjectInfo*, float, float Value, bool bUnregister)
	{
		if (bUnregister || Value == DistanceSignificance) return;
		DistanceSignificance = Value;
		if (!bCriticalActivity) Body->SetAnimationSignificance(Value);
	};
	Manager->RegisterObject(this, MobileAnomalyTag, Score, USignificanceManager::EPostSignificanceType::Sequential, Apply);
}

// 解除注册后不再让远距评分改变已死亡角色的动画或遗骸。
void UUWAnomalyComponent::UnregisterSignificance()
{
	auto* Manager = USignificanceManager::Get(GetWorld());
	if (Manager && Manager->GetManagedObject(this)) Manager->UnregisterObject(this);
}

// 关键事件不等待下一次距离采样，动作结束后还原当前距离档位。
void UUWAnomalyComponent::SetCriticalActivity(bool bActive)
{
	if (bDead || bCriticalActivity == bActive) return;
	bCriticalActivity = bActive;
	if (auto* Body = GetOwner<AUWAnomalyCharacter>())
	{
		Body->SetAnimationSignificance(GetActivitySignificance());
	}
}
