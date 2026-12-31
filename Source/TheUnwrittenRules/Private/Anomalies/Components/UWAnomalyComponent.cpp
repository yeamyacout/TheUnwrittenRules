#include "Anomalies/Components/UWAnomalyComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "GameFramework/Pawn.h"
#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "TimerManager.h"

// 关闭共享组件的逐帧更新。
UUWAnomalyComponent::UUWAnomalyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// 直接读取父蓝图传入的数据资产，校验通过后才初始化 GAS。
void UUWAnomalyComponent::InitializeAnomaly(UUWAnomalyDefinition* Definition)
{
	auto* Pawn = CastChecked<APawn>(GetOwner());
	if (bDead || Abilities || !IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
	{
		return;
	}
	if (!IsValid(Definition))
	{
		UE_LOG(LogTemp, Error, TEXT("%s: assign AnomalyDefinition before spawning."), *Pawn->GetPathName());
		return;
	}
	FUWGrantValidation Issues;
	Definition->ValidateSetup(Issues);
	if (!Issues.Report(Definition->GetPathName()))
	{
		return;
	}
	const auto& Config = Definition->AnomalySetup;
	Abilities = CastChecked<IAbilitySystemInterface>(Pawn)->GetAbilitySystemComponent();
	Abilities->InitAbilityActorInfo(Pawn, Pawn);
	//订阅广播，当控制器发生变化时执行函数
	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::ControllerChanged);
	if (!Pawn->HasAuthority())
	{
		return;
	}

	bCounterKill = Config.bCounterKill;
	bIndestructible = Config.bIndestructible;
	Disposition = Config.Disposition;
	if (Disposition.IsValid())
	{
		Abilities->AddLooseGameplayTag(Disposition);
	}
	//ASC提供的控制Attribute的一个函数，用来修改Attribute里的一个成员
	Abilities->SetNumericAttributeBase(UUWAnomalyAttributeSet::GetAnomalyLevelAttribute(),
		float(Config.AnomalyLevel));

	// 先授予全部能力并应用效果，确保出生能力可以访问完整配置。
	TArray<FGameplayAbilitySpecHandle> Startup;
	for (const FUWAbilityGrant& Row : Config.InitialAbilities)
	{
		FGameplayAbilitySpecHandle Handle;
		if (!Grants.GiveAbility(*Abilities, this, Handle, Row.Ability, Row.Level))
		{
			ShutdownAnomaly();
			return;
		}
		if (!Abilities)
		{
			return;
		}
		if (Handle.IsValid() && Row.bActivateOnSpawn)
		{
			Startup.Add(Handle);
		}
	}
	for (const FUWEffectGrant& Row : Config.InitialEffects)
	{
		if (Row.Effect && !Grants.ApplyEffect(*Abilities, this, Row))
		{
			UE_LOG(LogTemp, Error, TEXT("%s: failed to apply %s."), *Pawn->GetPathName(), *Row.Effect->GetName());
			ShutdownAnomaly();
			return;
		}
		if (!Abilities)
		{
			return;
		}
	}

	// 出生能力可以立即发起冲突，行为树就绪仍由 StartBehavior 单独通知。
	bGASReady = true;
	for (const FGameplayAbilitySpecHandle Handle : Startup)
	{
		if (!Abilities->TryActivateAbility(Handle, false))
		{
			UE_LOG(LogTemp, Error, TEXT("%s: startup ability %s failed."), *Pawn->GetPathName(), *Handle.ToString());
			ShutdownAnomaly();
			return;
		}
		if (bDead || !Abilities)
		{
			return;
		}
	}
	RegisterSignificance(*Definition);
	BehaviorTree = Config.BehaviorTree;
	StartBehavior();
}

// 让当前 AI 控制器运行配置的行为树，首次成功时通知蓝图。
void UUWAnomalyComponent::StartBehavior()
{
	auto* Pawn = CastChecked<APawn>(GetOwner());
	if (bDead || !Abilities || Pawn->IsActorBeingDestroyed())
	{
		return;
	}
	if (BehaviorTree)
	{
		if (!Pawn->GetController())
		{
			return; // 等待接管事件。
		}
		auto* Controller = Cast<AUWAnomalyAIController>(Pawn->GetController());
		if (!Controller || Controller->GetPawn() != Pawn)
		{
			UE_LOG(LogTemp, Error, TEXT("%s: %s requires an Anomaly AI Controller."), *Pawn->GetPathName(), *BehaviorTree->GetName());
			return;
		}
		Controller->StartAnomalyBehavior(BehaviorTree);
		if (bDead || !Abilities || Pawn->GetController() != Controller || !IsValid(Controller))
		{
			return;
		}
		const auto* Brain = Cast<UBehaviorTreeComponent>(Controller->GetBrainComponent());
		if (!Brain || !Brain->IsRunning() || Brain->GetRootTree() != BehaviorTree)
		{
			UE_LOG(LogTemp, Error, TEXT("%s: failed to start %s."), *Pawn->GetPathName(), *BehaviorTree->GetPathName());
			return;
		}
	}
	bReady = true;
	if (!bAnnouncedReady)
	{
		bAnnouncedReady = true;
		OnAnomalyReady.Broadcast();
	}
}

// 刷新能力关联信息，等新控制器接管后再启动行为树。
void UUWAnomalyComponent::ControllerChanged(APawn* Pawn, AController* Previous, AController* Current)
{
	if (bDead || !Abilities)
	{
		return;
	}
	Abilities->RefreshAbilityActorInfo();
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(PendingBehavior);
	if (!BehaviorTree)
	{
		return;
	}
	bReady = false;
	if (Current)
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

// 仅允许裁决器确认死亡，停止行为、能力和碰撞并广播一次。
bool UUWAnomalyComponent::Die(AActor* Killer)
{
	if (!CanParticipateInConflict() || bIndestructible || !GetOwner()->HasAuthority())
	{
		return false;
	}
	bDead = true;
	UnregisterSignificance();
	bReady = false;
	auto* Pawn = CastChecked<APawn>(GetOwner());
	GetWorld()->GetTimerManager().ClearTimer(PendingBehavior);
	Abilities->AddLooseGameplayTag(UWGameplayTags::State::Anomaly::Dead);
	if (auto* AI = Cast<AAIController>(Pawn->GetController()))
	{
		AI->StopMovement();
		if (auto* Brain = AI->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("Anomaly died"));
		}
	}
	if (auto* Character = Cast<ACharacter>(Pawn))
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->GetCharacterMovement()->DisableMovement();
	}
	Pawn->SetActorEnableCollision(false);
	if (Abilities)
	{
		Abilities->CancelAllAbilities();
	}
	if (IsValid(Pawn) && !Pawn->IsActorBeingDestroyed())
	{
		OnAnomalyDeath.Broadcast(Killer);
	}
	return true;
}

// 解除控制器监听并回收本组件授予的能力、效果和标签。
void UUWAnomalyComponent::ShutdownAnomaly()
{
	if (!Abilities)
	{
		return;
	}

	UnregisterSignificance();
	bReady = false;
	bAnnouncedReady = false;
	bGASReady = false;
	GetWorld()->GetTimerManager().ClearTimer(PendingBehavior);
	CastChecked<APawn>(GetOwner())->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::ControllerChanged);
	// 取消能力可能触发 EndPlay，先解除引用以避免重复清理。
	UAbilitySystemComponent* ASC = Abilities;
	Abilities = nullptr;
	Grants.RemoveFrom(*ASC);
	if (Disposition.IsValid())
	{
		ASC->RemoveLooseGameplayTag(Disposition);
		Disposition = FGameplayTag();
	}
	BehaviorTree = nullptr;
	ASC->ClearActorInfo();
}
