#include "Anomalies/Components/UWAnomalyComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "TimerManager.h"

// 关闭共享组件的逐帧更新。
UUWAnomalyComponent::UUWAnomalyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// 设置等级和立场，授予能力、应用效果并启动行为树。
void UUWAnomalyComponent::InitializeAnomaly(const FUWAnomalySetup& Setup)
{
	auto* Pawn = CastChecked<APawn>(GetOwner());
	if (Abilities || !IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
	{
		return;
	}
	Abilities = CastChecked<IAbilitySystemInterface>(Pawn)->GetAbilitySystemComponent();
	Abilities->InitAbilityActorInfo(Pawn, Pawn);
	//订阅广播，当控制器发生变化时执行函数
	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::ControllerChanged);
	if (!Pawn->HasAuthority())
	{
		return;
	}

	BehaviorTree = Setup.BehaviorTree;
	Disposition = Setup.Disposition;
	if (Disposition.IsValid())
	{
		Abilities->AddLooseGameplayTag(Disposition);
	}
	//ASC提供的控制Attribute的一个函数，用来修改Attribute里的一个成员
	Abilities->SetNumericAttributeBase(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute(),
		float(FMath::Max(1, Setup.AnomalyLevel)));

	// 先授予全部能力并应用效果，确保出生能力可以访问完整配置。
	TArray<FGameplayAbilitySpecHandle> Startup;
	for (const FUWAbilityGrant& Row : Setup.InitialAbilities)
	{
		const auto Handle = Grants.GiveAbility(*Abilities, this, Row.Ability, Row.Level);
		if (!Abilities)
		{
			return;
		}
		if (Handle.IsValid() && Row.bActivateOnSpawn)
		{
			Startup.Add(Handle);
		}
	}
	for (const FUWEffectGrant& Row : Setup.InitialEffects)
	{
		Grants.ApplyEffect(*Abilities, this, Row);
		if (!Abilities)
		{
			return;
		}
	}

	for (const FGameplayAbilitySpecHandle Handle : Startup)
	{
		Abilities->TryActivateAbility(Handle, false);
		if (!Abilities)
		{
			return; // A Blueprint may have destroyed its owner.
		}
	}
	bReady = true;
	StartBehavior();
	if (bReady)
	{
		OnAnomalyReady.Broadcast();
	}
}

// 让当前 AI 控制器运行配置的行为树。
void UUWAnomalyComponent::StartBehavior()
{
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	auto* AI = Cast<AAIController>(Pawn->GetController());
	if (!bReady || !BehaviorTree || !AI || AI->GetPawn() != Pawn)
	{
		return;
	}
	if (auto* Controller = Cast<AUWAnomalyAIController>(AI))
	{
		Controller->StartAnomalyBehavior(BehaviorTree);
	}
	else
	{
		AI->RunBehaviorTree(BehaviorTree);
	}
}

// 刷新能力关联信息，等新控制器接管后再启动行为树。
void UUWAnomalyComponent::ControllerChanged(APawn* Pawn, AController* Previous, AController* Current)
{
	Abilities->RefreshAbilityActorInfo();
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(PendingBehavior);
	if (bReady && Current && BehaviorTree)
	{
		// The controller is still inside Possess. Let it finish binding the new pawn first.
		PendingBehavior = Timers.SetTimerForNextTick(this, &ThisClass::StartBehavior);
	}
}

// 读取效果生效后的怪异等级。
float UUWAnomalyComponent::GetAnomalyLevel() const
{
	return Abilities ? Abilities->GetNumericAttribute(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute()) : 0.f;
}

// 解除控制器监听并回收本组件授予的能力、效果和标签。
void UUWAnomalyComponent::ShutdownAnomaly()
{
	if (!Abilities)
	{
		return;
	}

	bReady = false;
	GetWorld()->GetTimerManager().ClearTimer(PendingBehavior);
	CastChecked<APawn>(GetOwner())->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::ControllerChanged);
	Grants.RemoveFrom(*Abilities);
	if (Disposition.IsValid())
	{
		Abilities->RemoveLooseGameplayTag(Disposition);
		Disposition = FGameplayTag();
	}
	BehaviorTree = nullptr;
	Abilities->ClearActorInfo();
	Abilities = nullptr;
}
