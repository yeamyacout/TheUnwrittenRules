#include "Validation/UWAnomalyTestTypes.h"

#include "AbilitySystemComponent.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"

// 设置测试能力的实例化方式和执行端。
UUWTestAnomalyAbility::UUWTestAnomalyAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

// 记录激活时的怪异等级和手动能力授予状态。
void UUWTestAnomalyAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	const UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	LevelAtActivation = ASC->GetNumericAttribute(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute());
	bSawManualGrant = ASC->FindAbilitySpecFromClass(UUWTestManualAnomalyAbility::StaticClass()) != nullptr;
	const auto* Anomaly = ActorInfo->AvatarActor->FindComponentByClass<UUWAnomalyComponent>();
	bCanAttackBeforeAI = Anomaly && Anomaly->CanParticipateInConflict() && !Anomaly->IsAnomalyReady();
}

// 创建持续提高怪异等级的测试效果。
UUWTestAnomalyEffect::UUWTestAnomalyEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	auto& Bonus = Modifiers.AddDefaulted_GetRef();
	Bonus.Attribute = UUWAnomalyAttributeSet::GetAnomalyLevelAttribute();
	Bonus.ModifierOp = EGameplayModOp::Additive;
	Bonus.ModifierMagnitude = FScalableFloat(2.f);
}

#if WITH_DEV_AUTOMATION_TESTS

#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "Anomalies/StreetLamp/UWFeedingLamp.h"
#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "UObject/Package.h"

namespace UW::AnomalyTests
{
	// 创建并编译带有指定配置的临时怪异子蓝图。
	/** Exercise real Blueprint defaults without editing or saving any production packages. */
	template<typename PawnType>
	UClass* MakeChild(UClass* Parent, const FUWAnomalySetup& Setup)
	{
		const FString Name = TEXT("BP_TestAnomaly_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		auto* Package = CreatePackage(*(TEXT("/Temp/") + Name));
		Package->SetFlags(RF_Transient);
		auto* Child = FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(*Name), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!Child || !Child->GeneratedClass)
		{
			return nullptr;
		}
		Child->ClearFlags(RF_Standalone);
		auto* Defaults = CastChecked<PawnType>(Child->GeneratedClass->GetDefaultObject());
		auto* Definition = NewObject<UUWAnomalyDefinition>(Package);
		Definition->AnomalySetup = Setup;
		Defaults->AnomalyDefinition = Definition;
		FKismetEditorUtilities::CompileBlueprint(Child);
		Package->SetDirtyFlag(false);
		return Child->Status == BS_UpToDate ? Child->GeneratedClass.Get() : nullptr;
	}

	// 获取当前控制器正在运行的行为树。
	UBehaviorTree* ActiveTree(const APawn& Pawn)
	{
		const auto* AI = Cast<AAIController>(Pawn.GetController());
		const auto* Brain = AI ? Cast<UBehaviorTreeComponent>(AI->GetBrainComponent()) : nullptr;
		return Brain && Brain->IsRunning() ? Brain->GetRootTree() : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWAnomalySetupTest, "TheUnwrittenRules.Anomalies.BlueprintSetup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 验证两种怪异基类和路灯子蓝图的配置与运行结果。
bool FUWAnomalySetupTest::RunTest(const FString& Parameters)
{
	using namespace UW::AnomalyTests;
	auto* Fixed = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyPawn.BP_AnomalyPawn_C"));
	auto* Mobile = LoadClass<AUWAnomalyCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/Shared/BP_AnomalyCharacter.BP_AnomalyCharacter_C"));
	auto* Lamp = LoadClass<AUWAnomalyPawn>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Blueprints/BP_FeedingLamp.BP_FeedingLamp_C"));
	if (!TestNotNull(TEXT("Fixed parent"), Fixed) || !TestNotNull(TEXT("Mobile parent"), Mobile)
		|| !TestNotNull(TEXT("Lamp Blueprint"), Lamp))
	{
		return false;
	}
	const auto* LampDefaults = Lamp->GetDefaultObject<AUWAnomalyPawn>();
	if (!TestNotNull(TEXT("Lamp references its data asset"), LampDefaults->AnomalyDefinition.Get()))
	{
		return false;
	}
	const auto& LampSetup = LampDefaults->AnomalyDefinition->AnomalySetup;
	if (!TestNotNull(TEXT("Lamp has an assigned behavior tree"), LampSetup.BehaviorTree.Get()))
	{
		return false;
	}

	FTestWorldWrapper Test;
	if (!Test.CreateTestWorld(EWorldType::Game))
	{
		Test.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Test.GetTestWorld();
	if (!World->GetAISystem())
	{
		World->CreateAISystem();
	}
	if (!Test.BeginPlayInTestWorld())
	{
		Test.ForwardErrorMessages(this);
		return false;
	}

	// A real floor lets the character walk normally without a test map or navigation data.
	auto* Ground = World->SpawnActor<AActor>();
	auto* Floor = NewObject<UBoxComponent>(Ground);
	Ground->SetRootComponent(Floor);
	Floor->InitBoxExtent(FVector(2000, 2000, 10));
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetWorldLocation(FVector(0, 0, -10));
	Floor->RegisterComponent();

	// 在授予前同时报告错误等级，保留作者填写的数值。
	auto* InvalidDefinition = NewObject<UUWAnomalyDefinition>();
	auto& Invalid = InvalidDefinition->AnomalySetup;
	Invalid.AnomalyLevel = 0;
	auto& BadAbility = Invalid.InitialAbilities.AddDefaulted_GetRef();
	BadAbility.Ability = UUWTestAnomalyAbility::StaticClass();
	BadAbility.Level = -1;
	auto& BadEffect = Invalid.InitialEffects.AddDefaulted_GetRef();
	BadEffect.Effect = UUWTestAnomalyEffect::StaticClass();
	BadEffect.Level = 0.f;
	FUWGrantValidation Issues;
	InvalidDefinition->ValidateSetup(Issues);
	TestEqual(TEXT("Reject invalid anomaly, GA and GE levels"), Issues.Errors.Num(), 3);
	TestTrue(TEXT("Validation preserves authored levels"), Invalid.AnomalyLevel == 0 && BadAbility.Level == -1 && BadEffect.Level == 0.f);

	FUWAnomalySetup Setup;
	Setup.AnomalyLevel = 4;
	Setup.Disposition = UWGameplayTags::Anomaly::Disposition::Helpful;
	Setup.BehaviorTree = LampSetup.BehaviorTree;
	Setup.InitialAbilities.SetNum(4);
	Setup.InitialAbilities[0].Ability = UUWTestAnomalyAbility::StaticClass();
	Setup.InitialAbilities[0].Level = 5;
	Setup.InitialAbilities[0].bActivateOnSpawn = true;
	// An unfilled row and a duplicate must not prevent the distinct manual grant.
	Setup.InitialAbilities[2].Ability = UUWTestManualAnomalyAbility::StaticClass();
	Setup.InitialAbilities[2].Level = 3;
	Setup.InitialAbilities[3].Ability = UUWTestAnomalyAbility::StaticClass();
	Setup.InitialEffects.SetNum(3);
	Setup.InitialEffects[0].Effect = UUWTestAnomalyEffect::StaticClass();
	Setup.InitialEffects[0].Level = 2.f;
	Setup.InitialEffects[2].Effect = UUWTestAnomalyEffect::StaticClass();
	Setup.InitialEffects[2].Level = 7.f;

	// 验证一类怪异的能力、效果、控制器接管和资源清理。
	auto CheckFamily = [&]<typename PawnType>(UClass* Parent, const FVector& Position)
	{
		TestNull(TEXT("Base is unconfigured"), Parent->GetDefaultObject<PawnType>()->AnomalyDefinition.Get());

		UClass* Child = MakeChild<PawnType>(Parent, Setup);
		if (!TestNotNull(TEXT("Compiled child Blueprint"), Child))
		{
			return;
		}
		auto* Actor = World->SpawnActor<PawnType>(Child, Position, FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Spawned child"), Actor))
		{
			return;
		}
		Test.TickTestWorld(.02f);
		auto* ASC = Actor->GetAbilitySystemComponent();
		auto* Control = Cast<AUWAnomalyAIController>(Actor->GetController());
		if (!TestNotNull(TEXT("Actor has an ASC"), ASC) || !TestNotNull(TEXT("Shared AI controller"), Control))
		{
			return;
		}
		TestEqual(TEXT("Shared controller Blueprint"), Control->GetClass()->GetFName(), FName(TEXT("AIC_Anomaly_C")));
		TestTrue(TEXT("Setup ready and configured tree running"), Actor->AnomalyComponent->IsAnomalyReady()
			&& ActiveTree(*Actor) == Setup.BehaviorTree);
		TestTrue(TEXT("The ASC belongs to this pawn"), ASC->GetOwnerActor() == Actor && ASC->GetAvatarActor() == Actor);
		TestTrue(TEXT("Configured gameplay tag applied"), ASC->HasMatchingGameplayTag(Setup.Disposition));
		TestEqual(TEXT("Both effects modified the actual GAS attribute"), Actor->AnomalyComponent->GetAnomalyLevel(), 8.f);
		TestEqual(TEXT("Only two distinct grants"), ASC->GetActivatableAbilities().Num(), 2);

		const auto* Passive = ASC->FindAbilitySpecFromClass(UUWTestAnomalyAbility::StaticClass());
		const auto* Manual = ASC->FindAbilitySpecFromClass(UUWTestManualAnomalyAbility::StaticClass());
		if (!TestTrue(TEXT("Startup activated once, correct level"), Passive && Passive->Level == 5 && Passive->IsActive())
			|| !TestTrue(TEXT("Manual grant remains inactive"), Manual && Manual->Level == 3 && !Manual->IsActive()))
		{
			return;
		}
		const auto* Instance = Cast<UUWTestAnomalyAbility>(Passive->GetPrimaryInstance());
		TestTrue(TEXT("Auto activation saw the other grant and both effects"),
			Instance && Instance->bSawManualGrant && Instance->LevelAtActivation == 8.f);
		TestTrue(TEXT("Startup GA can fight before AI readiness"), Instance && Instance->bCanAttackBeforeAI);
		const auto OriginalHandle = Passive->Handle;
		TestTrue(TEXT("Manual ability can be activated"), ASC->TryActivateAbility(Manual->Handle, false));
		TArray<float> EffectLevels;
		for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
		{
			if (const auto* Effect = ASC->GetActiveGameplayEffect(Handle))
			{
				EffectLevels.Add(Effect->Spec.GetLevel());
			}
		}
		TestTrue(TEXT("Both effect row levels survive Blueprint compilation"), EffectLevels.Num() == 2
			&& EffectLevels.Contains(2.f) && EffectLevels.Contains(7.f));

		Control->UnPossess();
		TestFalse(TEXT("Tree needs a controller to be ready"), Actor->AnomalyComponent->IsAnomalyReady());
		Test.TickTestWorld(.02f);
		Control->Possess(Actor);
		Test.TickTestWorld(.02f);
		Test.TickTestWorld(.02f);
		TestTrue(TEXT("Repossession restarts behavior without duplicating GAS"),
			Actor->AnomalyComponent->IsAnomalyReady() && ActiveTree(*Actor) == Setup.BehaviorTree
			&& ASC->FindAbilitySpecFromHandle(OriginalHandle)
			&& ASC->GetActivatableAbilities().Num() == 2 && Actor->AnomalyComponent->GetAnomalyLevel() == 8.f);
		if constexpr (std::is_same_v<PawnType, AUWAnomalyCharacter>)
		{
			TestNotNull(TEXT("Character retains movement"), Actor->GetCharacterMovement());
			TestNotNull(TEXT("Character retains skeletal mesh"), Actor->GetMesh());
			const double StartX = Actor->GetActorLocation().X;
			for (int32 Frame = 0; Frame < 20; ++Frame)
			{
				Actor->AddMovementInput(FVector::ForwardVector);
				Test.TickTestWorld(.02f);
			}
			TestTrue(TEXT("AI-possessed character walks on the floor with GAS and behavior active"),
				Actor->GetCharacterMovement()->IsMovingOnGround() && Actor->GetActorLocation().X > StartX + 20.
				&& ActiveTree(*Actor) && Actor->AnomalyComponent->GetAnomalyLevel() == 8.f);
		}
		else
		{
			TestNull(TEXT("Fixed pawn needs no movement component"), Actor->GetMovementComponent());
		}
		Actor->Destroy();
		TestFalse(TEXT("EndPlay cleared grants"), ASC->FindAbilitySpecFromHandle(OriginalHandle) != nullptr);
		TestTrue(TEXT("EndPlay removed active effects"), ASC->GetActiveEffects(FGameplayEffectQuery()).IsEmpty());
		TestFalse(TEXT("EndPlay removed the disposition"), ASC->HasMatchingGameplayTag(Setup.Disposition));
	};

	CheckFamily.operator()<AUWAnomalyPawn>(Fixed, FVector(0, 0, 100));
	CheckFamily.operator()<AUWAnomalyCharacter>(Mobile, FVector(500, 0, 100));

	// An empty definition can replace the entire inherited setup without reviving the lamp grant.
	UClass* Disabled = MakeChild<AUWAnomalyPawn>(Lamp, FUWAnomalySetup{});
	auto* Empty = Disabled ? World->SpawnActor<AUWAnomalyPawn>(Disabled, FVector(1000, 0, 0), FRotator::ZeroRotator) : nullptr;
	if (TestNotNull(TEXT("Lamp variant without setup"), Empty))
	{
		Test.TickTestWorld(.02f);
		TestNull(TEXT("Empty tree selection leaves AI idle"), ActiveTree(*Empty));
		TestTrue(TEXT("Removal persists and no hard-coded grants return"), Empty->Abilities->GetActivatableAbilities().IsEmpty());
		Empty->Destroy();
	}

	// Add unrelated rows before the feeding ability to catch assumptions about its index.
	FUWAnomalySetup Variant = LampSetup;
	Variant.InitialAbilities.Insert(Setup.InitialAbilities[0], 0);
	Variant.InitialEffects = Setup.InitialEffects;
	Variant.BehaviorTree = DuplicateObject<UBehaviorTree>(LampSetup.BehaviorTree, GetTransientPackage());
	UClass* Extended = MakeChild<AUWAnomalyPawn>(Lamp, Variant);
	auto* WithExtra = Extended ? World->SpawnActor<AUWAnomalyPawn>(Extended, FVector(1500, 0, 0), FRotator::ZeroRotator) : nullptr;
	if (TestNotNull(TEXT("Extended lamp variant"), WithExtra))
	{
		Test.TickTestWorld(.02f);
		const auto* Rule = UUWFeedingLamp::FindLamp(WithExtra);
		TestTrue(TEXT("Extra rows preserve feeding ability lookup"), Rule && Rule->GetFeedingAbility()
			&& WithExtra->Abilities->GetActivatableAbilities().Num() == 2);
		TestTrue(TEXT("Tree replacement wins over the parent's selection"),
			Variant.BehaviorTree != LampSetup.BehaviorTree && ActiveTree(*WithExtra) == Variant.BehaviorTree);
		auto* Control = Cast<AAIController>(WithExtra->GetController());
		if (TestNotNull(TEXT("Extended lamp controller"), Control))
		{
			Control->UnPossess();
			const auto* Passive = WithExtra->Abilities->FindAbilitySpecFromClass(UUWTestAnomalyAbility::StaticClass());
			TestTrue(TEXT("Detaching the lamp controller preserves unrelated passives"), Passive && Passive->IsActive());
		}
		WithExtra->Destroy();
	}
	Test.ForwardErrorMessages(this);
	return !HasAnyErrors();
}

#endif
