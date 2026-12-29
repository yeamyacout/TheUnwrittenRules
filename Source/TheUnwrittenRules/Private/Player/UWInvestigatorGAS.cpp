#include "Player/UWInvestigatorCharacter.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/Abilities/Movement/UWGA_Sprint.h"
#include "Player/Abilities/Movement/UWGA_Crouch.h"
#include "Player/Abilities/Movement/UWGA_Vault.h"
#include "Player/Attributes/UWInvestigatorAttributeSet.h"
#include "Player/Effects/UWGE_StaminaDelta.h"

namespace UWPlayerStateTags = UWGameplayTags::State::Investigator;

// 返回当前调查员独立拥有的能力系统。
UAbilitySystemComponent* AUWInvestigatorCharacter::GetAbilitySystemComponent() const
{
	return Abilities;
}

// 从本角色的蓝图参数创建初始属性，重生时由新角色重新初始化。
void AUWInvestigatorCharacter::InitializeInvestigatorGAS()
{
	Abilities->InitAbilityActorInfo(this, this);
	if (!HasAuthority())
	{
		return;
	}

	using FAttributes = UUWInvestigatorAttributeSet;
	const float Capacity = FMath::Max(1.f, InitialMaxStamina);
	Abilities->SetNumericAttributeBase(FAttributes::GetMaxStaminaAttribute(), Capacity);
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaAttribute(), Capacity);
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaConsumptionRateAttribute(), Capacity / FMath::Max(0.1f, SprintDuration));
	Abilities->SetNumericAttributeBase(FAttributes::GetStaminaRecoveryRateAttribute(), Capacity / FMath::Max(0.1f, RecoveryDuration));
	Abilities->SetNumericAttributeBase(FAttributes::GetWalkSpeedAttribute(), WalkSpeed);
	Abilities->SetNumericAttributeBase(FAttributes::GetSprintSpeedAttribute(), SprintSpeed);
	Abilities->SetNumericAttributeBase(FAttributes::GetCrouchSpeedAttribute(), GetCharacterMovement()->MaxWalkSpeedCrouched);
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

	GrantInitialAbilitiesAndEffects();
}

// 保留三个按键绑定，再合并角色和共用表格中的初始能力与效果。
void AUWInvestigatorCharacter::GrantInitialAbilitiesAndEffects()
{
	const FUWInvestigatorAbilitySet* Shared = SharedAbilitySet.IsNull() ? nullptr
		: SharedAbilitySet.GetRow<FUWInvestigatorAbilitySet>(TEXT("Investigator.SharedAbilitySet"));

	SprintHandle = Grants.GiveAbility(*Abilities, this, SprintAbility);
	CrouchHandle = Grants.GiveAbility(*Abilities, this, CrouchAbility);
	VaultHandle = Grants.GiveAbility(*Abilities, this, VaultAbility);

	// 人物能力优先于共用表格，效果按共用表格、人物配置的顺序应用。
	const FUWInvestigatorAbilitySet* Local = &InitialGrants;
	for (const auto* Set : { Local, Shared })
	{
		if (!Set)
		{
			continue;
		}
		for (const FUWAbilityGrant& Row : Set->InitialAbilities)
		{
			const auto Handle = Grants.GiveAbility(*Abilities, this, Row.Ability, Row.Level);
			if (IsActorBeingDestroyed() || bConsumed)
			{
				return;
			}
			if (Handle.IsValid() && Row.bActivateOnSpawn)
			{
				PendingStartupAbilities.Add(Handle);
			}
		}
	}
	for (const auto* Set : { Shared, Local })
	{
		if (!Set)
		{
			continue;
		}
		for (const FUWEffectGrant& Row : Set->InitialEffects)
		{
			Grants.ApplyEffect(*Abilities, this, Row);
			if (IsActorBeingDestroyed() || bConsumed)
			{
				return;
			}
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
		Abilities->TryActivateAbility(Handle, false);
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

// 仅清理本次出生授予的能力和持续效果，保留其他来源的独立授予。
void AUWInvestigatorCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bSprintHeld = false;
	PendingStartupAbilities.Reset();
	Grants.RemoveFrom(*Abilities);
	StaminaDeltaSpec.Clear();
	Super::EndPlay(EndPlayReason);
}

// 保留按键意图，允许力竭恢复、落地或结束翻越后继续冲刺。
void AUWInvestigatorCharacter::SetSprintHeld(bool bHeld)
{
	bSprintHeld = bHeld && !bConsumed;
	if (!bSprintHeld)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, SprintHandle);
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
	return bSprintHeld && SprintHandle.IsValid() && !bConsumed && !bIsCrouched && !IsVaulting()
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
	else if (bOwnsExhaustionTag && GetStaminaFraction() >= SprintRestartFraction)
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
	else if (Tag == UWPlayerStateTags::BlockCrouch)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, CrouchHandle);
	}
	else if (Tag == UWPlayerStateTags::BlockVault)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, VaultHandle);
	}
}

// 依据实际冲刺状态计算本帧消耗或恢复，再用即时 GE 写入属性集。
void AUWInvestigatorCharacter::UpdateStamina(float DeltaSeconds)
{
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
		RecoveryRemaining = RecoveryDelay;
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
	if (Delta != 0.f && StaminaDeltaSpec.IsValid())
	{
		FGameplayEffectSpec& Spec = *StaminaDeltaSpec.Data.Get();
		Spec.RecaptureSourceActorTags();
		Spec.SetSetByCallerMagnitude(UWGameplayTags::Data::Investigator::StaminaDelta, Delta);
		Abilities->ApplyGameplayEffectSpecToSelf(Spec);
	}
}

// 根据控制器传来的按键状态控制蹲伏能力。
void AUWInvestigatorCharacter::SetCrouchHeld(bool bHeld)
{
	if (!bHeld)
	{
		FUWGrantedHandles::CancelIfActive(*Abilities, CrouchHandle);
	}
	else if (CrouchHandle.IsValid() && !bConsumed)
	{
		Abilities->TryActivateAbility(CrouchHandle, false);
	}
}

// 蓝图需要真实的起跨结果，不能只看 GAS 是否接受激活请求。
bool AUWInvestigatorCharacter::TryVault()
{
	return !bConsumed && !IsVaulting() && VaultHandle.IsValid()
		&& Abilities->TryActivateAbility(VaultHandle, false) && IsVaulting();
}
