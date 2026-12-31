#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "Framework/UWPlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Gameplay/Interaction/UWPhysicsInteractable.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWStackTest, "TheUnwrittenRules.Player.ItemStack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 验证落稳的物品能承重，拿放、堆叠和失去支撑后都不会穿透或悬空。
bool FUWStackTest::RunTest(const FString& Parameters)
{
	// 使用关卡中实际摆放的物品蓝图和碰撞几何。
	auto ItemClass = [](const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/TheUnwrittenRules/Gameplay/Interaction/Blueprints/BP_%s.BP_%s_C"), Name, Name);
		return LoadClass<AUWPhysicsInteractable>(nullptr, *Path);
	};
	auto* Chair = ItemClass(TEXT("Chair"));
	auto* Mirror = ItemClass(TEXT("Mirror"));
	auto* Stone = ItemClass(TEXT("Stone"));
	auto* PlayerClass = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	auto* ControllerClass = LoadClass<AUWPlayerController>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWPlayerController.BP_UWPlayerController_C"));
	FTestWorldWrapper Test;
	if (!Chair || !Mirror || !Stone || !PlayerClass || !ControllerClass || !Test.CreateTestWorld(EWorldType::Game)) return false;
	auto* World = Test.GetTestWorld();
	if (!World->GetAISystem()) World->CreateAISystem();
	World->GetWorldSettings()->DefaultGameMode = LoadClass<AUWGameMode>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Core/Framework/BP_UWGameMode.BP_UWGameMode_C"));
	if (!Test.BeginPlayInTestWorld()) return false;
	FAssetCompilingManager::Get().FinishAllCompilation();

	// 搭建地面或测试台，不依赖现有关卡。
	auto Platform = [World](FVector Center, FVector Extent)
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->SetWorldLocation(Center);
		Box->RegisterComponent();
	};
	Platform(FVector(0, 0, -10), FVector(1500, 1500, 10));
	// 让真实刚体、抓取组件和落稳计时器共同推进。
	auto Step = [&Test](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame) Test.TickTestWorld(1.f / 60.f);
	};
	// 按碰撞体最低处计算接触高度，木椅还要算上椅腿。
	auto Bottom = [](const AUWPhysicsInteractable* Item)
	{
		return Item->Mesh->GetBodySetup()->AggGeom.CalcAABB(Item->GetActorTransform()).Min.Z;
	};

	const FRotator Flat(90, 90, 0);
	for (auto* Lower : {Chair, Mirror, Stone})
	{
		for (auto* Upper : {Mirror, Stone, Chair})
		{
			const FString Label = Upper->GetName() + TEXT(" on ") + Lower->GetName();
			const bool bSeat = Lower == Chair;
			auto* Base = World->SpawnActor<AUWPhysicsInteractable>(Lower, FVector(450, 0, bSeat ? 48 : 8),
				Lower == Mirror ? Flat : FRotator::ZeroRotator);
			if (!Base) return false;
			Step(120);
			if (!TestFalse(Label + TEXT(" base settled before contact"), Base->Mesh->IsSimulatingPhysics())) return false;
			const FTransform Rest = Base->GetActorTransform();
			// 让镜子的长边沿椅面横放，短边与靠背保持间隙。
			const bool bUnstable = Lower == Stone || (bSeat && Upper == Chair);
			FVector Above = Rest.GetLocation() + FVector(bSeat ? -8 : 0, 0, Lower == Stone ? 5.25 : 2.5);
			// 小石头只需碰到一根椅腿，椅摞椅则让上面的椅子从靠背上方落下。
			if (Lower == Stone && Upper == Chair) Above += FVector(-17., -17., 0.);
			const double Height = Upper == Chair ? (bSeat ? 64. : 48.) : 11.;
			auto* Top = World->SpawnActor<AUWPhysicsInteractable>(Upper, Above + FVector(0, 0, Height),
				Upper == Mirror ? Flat : FRotator::ZeroRotator);
			if (!Top) return false;
			if (bUnstable)
			{
				// 不要求不稳定的组合保持平衡，验证下落速度在到达地板之前就因接触而改变。
				double Previous = 0.;
				double ContactHeight = 0.;
				for (int32 Frame = 0; Frame < 30; ++Frame)
				{
					Step(1);
					const double Speed = Top->Mesh->GetPhysicsLinearVelocity().Z;
					if (Speed > Previous + 5.)
					{
						ContactHeight = Bottom(Top);
						break;
					}
					Previous = Speed;
				}
				AddInfo(FString::Printf(TEXT("%s first contact above floor=%.2f"), *Label, ContactHeight));
				TestTrue(Label + TEXT(" contacts base before floor"), ContactHeight > 2. && Base->GetActorTransform().Equals(Rest, .1));
				Top->Destroy();
				Base->Destroy();
				continue;
			}
			Step(180);
			const double Gap = Bottom(Top) - Above.Z;
			TestTrue(Label + TEXT(" rests on the surface"), FMath::Abs(Gap) < 1.5 && !Top->Mesh->IsSimulatingPhysics());
			TestTrue(Label + TEXT(" base remains fixed"), Base->GetActorTransform().Equals(Rest, .1));
			const FTransform OnTop = Top->GetActorTransform();
			Step(60);
			TestTrue(Label + TEXT(" remains stable"), Top->GetActorTransform().Equals(OnTop, .1));
			Base->Destroy();
			Step(180);
			AddInfo(FString::Printf(TEXT("%s surface=%.2f gap=%.2f after removal=%.2f"), *Label, Above.Z, Gap, Bottom(Top)));
			TestTrue(Label + TEXT(" falls to the floor when its support is removed"),
				FMath::Abs(Bottom(Top)) < 1.5 && !Top->Mesh->IsSimulatingPhysics());
			Top->Destroy();
		}
	}

	auto* Player = World->SpawnActor<AUWInvestigatorCharacter>(PlayerClass, FVector(0, 0, 92), FRotator::ZeroRotator);
	auto* PC = World->SpawnActor<AUWPlayerController>(ControllerClass);
	if (!Player || !Player->InteractionComponent || !PC) return false;
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Step(18);
	auto* Camera = Player->FindComponentByClass<UCameraComponent>();
	if (!Camera) return false;
	// 通过调查员的真实输入触发拾取和轻放，保留物理手柄的定位过程。
	auto Tap = [Player]()
	{
		const auto Input = UWGameplayTags::Input::Interact.GetTag();
		Player->SetAbilityInput(Input, true);
		Player->SetAbilityInput(Input, false);
	};
	auto* Held = World->SpawnActor<AUWPhysicsInteractable>(Mirror, Camera->GetComponentLocation() + FVector(115, 0, 0),
		FRotator::ZeroRotator);
	if (!Held) return false;
	Tap();
	Player->InteractionComponent->AdjustDistance(4.f);
	Step(60);
	if (!TestTrue(TEXT("Investigator holds the mirror"), Player->InteractionComponent->GetHeldItem() == Held)) return false;
	// 用平台把真实椅面垫到镜框下方八厘米，避免测例依赖相机高度和持物距离。
	const FVector At = Held->GetActorLocation();
	const FVector Stand(At.X + 6., At.Y, Bottom(Held) - 8. - 46.5);
	Platform(Stand - FVector(0, 0, 3), FVector(22, 22, 3));
	auto* Seat = World->SpawnActor<AUWPhysicsInteractable>(Chair, Stand + FVector(0, 0, 48), FRotator::ZeroRotator);
	if (!Seat) return false;
	Step(120);
	const double Surface = Seat->GetActorLocation().Z + 2.5;
	const double Start = Bottom(Held);
	TestFalse(TEXT("Chair is fixed before gentle placement"), Seat->Mesh->IsSimulatingPhysics());
	Player->InteractionComponent->SecondaryInteraction();
	Step(6);
	TestTrue(TEXT("Mirror lowers gently toward the chair"), Player->InteractionComponent->GetHeldItem() == Held
		&& Bottom(Held) < Start - 1. && Bottom(Held) >= Surface - .5);
	Step(120);
	AddInfo(FString::Printf(TEXT("Held mirror bottom=%.2f seat=%.2f final=%.2f"), Start, Surface, Bottom(Held)));
	TestTrue(TEXT("Released mirror remains on the seat"), !Player->InteractionComponent->GetHeldItem()
		&& !Held->Mesh->IsSimulatingPhysics() && FMath::Abs(Bottom(Held) - Surface) < 1.5);
	// 瞄准椅面前沿再拿起椅子，确认镜子同时恢复刚体模拟。
	const FVector Front = Seat->GetActorLocation() - FVector(19, 0, 0);
	PC->SetControlRotation((Front - Camera->GetComponentLocation()).Rotation());
	Tap();
	TestTrue(TEXT("Taking the supporting chair releases the mirror"),
		Player->InteractionComponent->GetHeldItem() == Seat && Held->Mesh->IsSimulatingPhysics());
	Player->InteractionComponent->SecondaryInteraction();
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
