#pragma once

#include "AI/NavigationSystemBase.h"
#include "Components/BoxComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "UObject/UnrealType.h"

// 复用带一面墙和可通行街道的导航场地，每个测试各自拥有独立世界。
inline bool BuildWatchmanNavigation(FAutomationTestBase& Checks, UWorld* World, bool bDoorway = false)
{
	// 临时世界独立构建导航，不依赖关卡内烘焙数据，也不改动项目的导航设置。
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode, nullptr, false);
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	auto* Bounds = World->SpawnActor<ANavMeshBoundsVolume>();
	if (!Nav || !Bounds)
	{
		Checks.AddError(TEXT("Watchman patrol requires a navigation system and bounds"));
		return false;
	}
	// 仅此单人测试世界使用普通寻路，避免销毁最后一块网格时人群管理器再查找替代网格。
	const auto* CrowdClass = FindFProperty<FSoftClassProperty>(Nav->GetClass(), TEXT("CrowdManagerClass"));
	if (!CrowdClass || Nav->IsTemplate() || Nav->GetWorld() != World || Nav->IsWorldInitDone())
	{
		Checks.AddError(TEXT("Expected an uninitialized navigation system for this test world"));
		return false;
	}
	CrowdClass->ClearValue_InContainer(Nav);

	// 导航体积读取所有组件的包围盒，无需创建或保存 BSP 笔刷。
	auto* Area = NewObject<UBoxComponent>(Bounds);
	Area->SetupAttachment(Bounds->GetRootComponent());
	Area->SetMobility(EComponentMobility::Static);
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetCanEverAffectNavigation(false);
	Area->InitBoxExtent(FVector(1150, 850, 350));
	Area->RegisterComponent();
	// 为导航和角色移动提供相同的静态碰撞几何。
	auto Box = [World](const FVector& Center, const FVector& Extent)
	{
		auto* Owner = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Owner);
		Owner->SetRootComponent(Shape);
		Shape->SetMobility(EComponentMobility::Static);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->InitBoxExtent(Extent);
		Shape->SetWorldLocation(Center);
		Shape->RegisterComponent();
	};
	Box(FVector(0, 0, -40), FVector(1200, 900, 40));
	Box(FVector(0, 0, 130), FVector(50, 165, 130));
	if (bDoorway)
	{
		// 门轴在 (-11,365)，门洞向 +Y 延伸 130 厘米，上方仍可从外侧绕行。
		Box(FVector(0, 260, 130), FVector(8, 95, 130));
		Box(FVector(0, 565, 130), FVector(8, 60, 130));
	}
	auto* Data = Nav->CreateNavigationDataInstanceInLevel(Nav->GetDefaultSupportedAgentConfig(), World->PersistentLevel);
	if (!Checks.TestNotNull(TEXT("Temporary navigation data"), Data))
	{
		return false;
	}
	Data->MarkRequiresInitialRebuild();
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
	Data->EnsureBuildCompletion();
	return true;
}
