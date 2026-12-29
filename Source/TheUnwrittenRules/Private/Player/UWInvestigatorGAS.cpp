#include "Player/UWInvestigatorCharacter.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/Attributes/UWInvestigatorAttributeSet.h"
#include "Player/Data/UWInvestigatorDefinition.h"
#include "Player/Effects/UWGE_StaminaDelta.h"

namespace UWPlayerStateTags = UWGameplayTags::State::Investigator;

// 返回当前调查员独立拥有的能力系统。
UAbilitySystemComponent* AUWInvestigatorCharacter::GetAbilitySystemComponent() const
{
	return Abilities;
}

// 从调查员数据资产创建初始属性，重生时由新角色重新初始化。
void AUWInvestigatorCharacter::InitializeInvestigatorGAS()
{
	Abilities->InitAbilityActorInfo(this, this);
	if (!HasAuthority())
	{
		return;
	}

	if (!IsValid(InvestigatorDefinition))
	{
		UE_LOG(LogTemp, Error, TEXT("%s: assign an InvestigatorDefinition before spawning."), *GetPathName());
		return;
	}
	const auto& Definition = *InvestigatorDefinition;
	FUWGrantValidation Issues;
	Definition.ValidateSetup(Issues);
	if (!Issues.Report(Definition.GetPathName()))
	{
		return;
	}

	using FAttributes = UUWInvestigatorAttributeSet;
	const float Capacity = Definition.InitialMaxStamina;
	Abilities->SetNumericAttributeBase(FAttributes::GetMaxStaminaAttribute(), Capacity);
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaAttribute(), Capacity);
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaConsumptionRateAttribute(), Definition.StaminaConsumptionRate);
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaRecoveryRateAttribute(), Definition.StaminaRecoveryRate);
	Abilities->SetNumericAttributeBase(FAttributes::GetWalkSpeedAttribute(), Definition.WalkSpeed);
	Abilities->SetNumericAttributeBase(FAttributes::GetSprintSpeedAttribute(), Definition.SprintSpeed);
	Abilities->SetNumericAttributeBase(FAttributes::GetCrouchSpeedAttribute(), Definition.CrouchSpeed);
	ApplyMovementSpeed(false);

	for (const FGameplayAttribute& Attribute : { FAttributes::GetStaminaAttribute(), FAttributes::GetMaxStaminaAttribute() })
	{
		Abilities->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::OnStaminaChanged);
	}
	for (const FGameplayAttribute& Attribute : { FAttributes::GetWalkSpeedAttribute(), FAttributes::GetSprintSpeedAttribute(),
		FAttributes::GetCrouchSpeedAttribute() })
	{
		Abilities->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::OnSpeedChanged);
	}
	for (const FGameplayTag& Tag : { UWPlayerStateTags::BlockSprint.GetTag(), UWPlayerStateTags::Exhausted.GetTag(),
		UWPlayerStateTags::BlockCrouch.GetTag(), UWPlayerStateTags::BlockVault.GetTag() })
	{
		Abilities->RegisterGameplayTagEvent(Tag).AddUObject(this, &ThisClass::OnMovementBlocked);
	}

	// 同一调查员复用体力变化规格，每次应用前更新来源标签和本次增量。
	StaminaDeltaSpec = Abilities->MakeOutgoingSpec(UUWGE_StaminaDelta::StaticClass(), 1.f, Abilities->MakeEffectContext());

	if (!StaminaDeltaSpec.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("%s: failed to create stamina effect."), *GetPathName());
		return;
	}
	GrantInitialAbilitiesAndEffects();
}

// 按数据资产授予能力，再依次应用出生效果。
void AUWInvestigatorCharacter::GrantInitialAbilitiesAndEffects()
{
	for (const auto& Row : InvestigatorDefinition->InitialAbilities)
	{
		FGameplayAbilitySpecHandle Handle;
		if (!Grants.GiveAbility(*Abilities, this, Handle, Row.Ability, Row.Level, Row.InputTag))
		{
			ReleaseInvestigatorGrants();
			return;
		}
		if (IsActorBeingDestroyed() || bConsumed)
		{
			return;
		}
		if (!Handle.IsValid())
		{
			continue;
		}
		// 体力循环只缓存冲刺能力的运行时句柄，换键不影响冲刺判定。
		if (Row.Ability.GetDefaultObject()->GetAssetTags().HasTagExact(UWGameplayTags::Ability::Investigator::Sprint))
		{
			SprintHandle = Handle;
		}
		if (Row.bActivateOnSpawn)
		{
			PendingStartupAbilities.Add(Handle);
		}
	}
	for (const auto& Row : InvestigatorDefinition->InitialEffects)
	{
		if (Row.Effect && !Grants.ApplyEffect(*Abilities, this, Row))
		{
			UE_LOG(LogTemp, Error, TEXT("%s: failed to apply %s."), *GetPathName(), *Row.Effect->GetName());
			ReleaseInvestigatorGrants();
			return;
		}
		if (IsActorBeingDestroyed() || bConsumed)
		{
			return;
		}
	}
}

// 处理先接管后进入游戏的调查员。
void AUWInvestigatorCharacter::BeginPlay()
{
	Super::BeginPlay();
	ActivateStartupAbilities();
}

// 两种接管顺序共用同一批待激活能力，重复接管不会重新激活。
void AUWInvestigatorCharacter::ActivateStartupAbilities()
{
	if (!HasActorBegunPlay() || !GetController() || PendingStartupAbilities.IsEmpty())
	{
		return;
	}
	const TArray<FGameplayAbilitySpecHandle> Startup = MoveTemp(PendingStartupAbilities);
	for (const FGameplayAbilitySpecHandle Handle : Startup)
	{
		if (bConsumed || IsActorBeingDestroyed())
		{
			break;
		}
		if (!Abilities->TryActivateAbility(Handle, false))
		{
			UE_LOG(LogTemp, Error, TEXT("%s: startup ability %s failed."), *GetPathName(), *Handle.ToString());
			ReleaseInvestigatorGrants();
			return;
		}
	}
}

// 控制器变化后重新关联本角色的 ASC。
void AUWInvestigatorCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	if (Abilities->IsRegistered() && Abilities->GetAvatarActor() == this)
	{
		Abilities->RefreshAbilityActorInfo();
		ActivateStartupAbilities();
	}
}

// 在初始化失败或角色离场时回收当前调查员的授予和缓存。
void AUWInvestigatorCharacter::ReleaseInvestigatorGrants()
{
	SprintHandle = FGameplayAbilitySpecHandle();
	PendingStartupAbilities.Reset();
	Grants.RemoveFrom(*Abilities);
	StaminaDeltaSpec.Clear();
}

// 离场时保留其他来源的独立授予。
void AUWInvestigatorCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseInvestigatorGrants();
	Super::EndPlay(EndPlayReason);
}

// 按精确输入标签把按下和松开事件转交给本角色的能力。
void AUWInvestigatorCharacter::SetAbilityInput(FGameplayTag InputTag, bool bPressed)
{
	if (bConsumed || !InputTag.IsValid())
	{
		return;
	}

	FScopedAbilityListLock Lock(*Abilities);
	for (FGameplayAbilitySpec& Spec : Abilities->GetActivatableAbilities())
	{
		if (Spec.PendingRemove || !Spec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			continue;
		}
		if (Spec.InputPressed == bPressed)
		{
			return;
		}
		Spec.InputPressed = bPressed;
		if (!Spec.IsActive())
		{
			// 冲刺由体力循环在真正移动时启动，按住不动不会反复提交。
			if (bPressed && Spec.Handle != SprintHandle)
			{
				Abilities->TryActivateAbility(Spec.Handle, false);
			}
			return;
		}

		auto* Instance = Spec.GetPrimaryInstance();
		const FPredictionKey Key = Instance
			? Instance->GetCurrentActivationInfoRef().GetActivationPredictionKey() : FPredictionKey();
		if (bPressed)
		{
			Abilities->AbilitySpecInputPressed(Spec);
		}
		else
		{
			Abilities->AbilitySpecInputReleased(Spec);
		}
		// 将输入同步给蓝图的 Wait Input Press 和 Wait Input Release 任务。
		if (Spec.IsActive())
		{
			Abilities->InvokeReplicatedEvent(bPressed ? EAbilityGenericReplicatedEvent::InputPressed
				: EAbilityGenericReplicatedEvent::InputReleased, Spec.Handle, Key);
		}
		return;
	}
}

// 返回归一化体力，兼容现有蓝图和重生逻辑。
float AUWInvestigatorCharacter::GetStaminaFraction() const
{
	return FMath::Clamp(Attributes->GetStamina() / FMath::Max(1.f, Attributes->GetMaxStamina()), 0.f, 1.f);
}

// 以冲刺能力持有的状态标签判断是否在冲刺。
bool AUWInvestigatorCharacter::IsSprinting() const
{
	return Abilities->HasMatchingGameplayTag(UWPlayerStateTags::Sprinting);
}

// 动画可以在移动更新之前读取冲刺意图。
bool AUWInvestigatorCharacter::HasSprintIntent() const
{
	const auto* Sprint = SprintHandle.IsValid() ? Abilities->FindAbilitySpecFromHandle(SprintHandle) : nullptr;
	return Sprint && Sprint->InputPressed && !bConsumed && !bIsCrouched && !IsVaulting()
		&& !GetCharacterMovement()->bWantsToCrouch && Attributes->GetStamina() > 0.f
		&& !Abilities->HasMatchingGameplayTag(UWPlayerStateTags::Exhausted)
		&& !Abilities->HasMatchingGameplayTag(UWPlayerStateTags::BlockSprint);
}

// 站立不动或顶墙时不启动冲刺，也不消耗体力。
bool AUWInvestigatorCharacter::CanSprintNow() const
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	return HasSprintIntent() && Movement->IsMovingOnGround()
		&& !Movement->GetCurrentAcceleration().IsNearlyZero() && GetVelocity().SizeSquared2D() > 1.0;
}

// 将当前生效的速度属性同步给移动组件。
void AUWInvestigatorCharacter::ApplyMovementSpeed(bool bSprint)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = bSprint ? Attributes->GetSprintSpeed() : Attributes->GetWalkSpeed();
	Movement->MaxWalkSpeedCrouched = Attributes->GetCrouchSpeed();
}

// 速度类效果生效或移除时刷新移动上限。
void AUWInvestigatorCharacter::OnSpeedChanged(const FOnAttributeChangeData& Change)
{
	ApplyMovementSpeed(IsSprinting());
}

// 只撤回自身添加的力竭标签，不会清除其他效果施加的限制。
void AUWInvestigatorCharacter::OnStaminaChanged(const FOnAttributeChangeData& Change)
{
	if (Attributes->GetStamina() <= 0.f && !bOwnsExhaustionTag)
	{
		bOwnsExhaustionTag = true;
		Abilities->AddLooseGameplayTag(UWPlayerStateTags::Exhausted);
	}
	else if (bOwnsExhaustionTag && GetStaminaFraction() >= InvestigatorDefinition->SprintRestartFraction)
	{
		bOwnsExhaustionTag = false;
		Abilities->RemoveLooseGameplayTag(UWPlayerStateTags::Exhausted);
	}
}

// 激活阻断只拦截新请求，已经运行的动作在这里取消。
void AUWInvestigatorCharacter::OnMovementBlocked(FGameplayTag Tag, int32 Count)
{
	if (Count <= 0)
	{
		return;
	}
	if (Tag == UWPlayerStateTags::BlockSprint || Tag == UWPlayerStateTags::Exhausted)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, SprintHandle);
	}
	else if (Tag == UWPlayerStateTags::BlockCrouch || Tag == UWPlayerStateTags::BlockVault)
	{
		const FGameplayTagContainer BlockedAbilities(Tag == UWPlayerStateTags::BlockCrouch
			? UWGameplayTags::Ability::Investigator::Crouch.GetTag() : UWGameplayTags::Ability::Investigator::Vault.GetTag());
		Abilities->CancelAbilities(&BlockedAbilities);
	}
}

// 依据实际冲刺状态计算本帧消耗或恢复，再用即时 GE 写入属性集。
void AUWInvestigatorCharacter::UpdateStamina(float DeltaSeconds)
{
	if (!StaminaDeltaSpec.IsValid())
	{
		return;
	}
	const bool bWantsSprint = CanSprintNow();
	const bool bWasSprinting = IsSprinting();
	if (bWantsSprint && !bWasSprinting)
	{
		Abilities->TryActivateAbility(SprintHandle, false);
	}
	else if (!bWantsSprint && bWasSprinting)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, SprintHandle);
	}

	float Delta = 0.f;
	if (IsSprinting())
	{
		Delta = -DeltaSeconds * Attributes->GetStaminaConsumptionRate();
		RecoveryRemaining = InvestigatorDefinition->RecoveryDelay;
	}
	else
	{
		const float RecoverySeconds = FMath::Max(0.f, DeltaSeconds - RecoveryRemaining);
		RecoveryRemaining = FMath::Max(0.f, RecoveryRemaining - DeltaSeconds);
		if (Attributes->GetStamina() < Attributes->GetMaxStamina())
		{
			Delta = RecoverySeconds * Attributes->GetStaminaRecoveryRate();
		}
	}
	if (Delta != 0.f)
	{
		FGameplayEffectSpec& Spec = *StaminaDeltaSpec.Data.Get();
		Spec.RecaptureSourceActorTags();
		Spec.SetSetByCallerMagnitude(UWGameplayTags::Data::Investigator::StaminaDelta, Delta);
		Abilities->ApplyGameplayEffectSpecToSelf(Spec);
	}
}
