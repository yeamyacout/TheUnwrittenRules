#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/Character.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "Player/Abilities/UWInvestigatorAbilitySet.h"
#include "UWInvestigatorCharacter.generated.h"

class UAbilitySystemComponent;
class UUWGA_Sprint;
class UUWGA_Crouch;
class UUWGA_Vault;
class UUWInvestigatorAttributeSet;
class UCameraComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UUWVaultComponent;

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWInvestigatorCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	// 配置调查员的移动、第一人称镜头和全身网格。
	AUWInvestigatorCharacter();

	// 返回当前调查员独立拥有的能力系统。
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// 返回第一人称视角使用的身体网格组件。
	UFUNCTION(BlueprintPure, Category="Investigator|View")
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	// 将移动输入转换为角色的前后和左右移动。
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void MoveInvestigator(FVector2D Axis);

	// 根据视角输入调整水平朝向和俯仰角。
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void LookAround(FVector2D Axis);

	// 根据按键状态请求蹲下或起身。
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void SetCrouchHeld(bool bHeld);

	// 记录玩家是否按住冲刺键。
	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	void SetSprintHeld(bool bHeld);

	// 返回当前剩余体力的比例。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetStaminaFraction() const;

	// 判断调查员是否正在冲刺。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsSprinting() const;

	// 判断玩家是否按住冲刺键且当前姿态和体力允许冲刺。
	bool HasSprintIntent() const;

	// 判断调查员是否正在翻越障碍。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsVaulting() const;

	// 返回当前翻越动作的进度。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetVaultProgress() const;

	// 返回平滑处理后的蹲伏混合权重。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetCrouchAlpha() const { return FMath::SmoothStep(0.f, 1.f, StanceProgress); }

	// 返回调查员当前的移动步态。
	// One unit per gait, independent of Blueprint speed changes.
	float GetGait(float Speed) const;

	// 检查障碍物、净空和落点，条件满足时开始翻越。
	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	bool TryVault();

	// 判断调查员是否已被吞噬。
	UFUNCTION(BlueprintPure, Category="Investigator")
	bool IsConsumed() const { return bConsumed; }

	// 每帧更新调查员的体力、姿态和翻越过程。
	virtual void Tick(float DeltaSeconds) override;
	// 翻越时根据当前视角平滑调整镜头下俯角度。
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	// 进入蹲伏时补偿胶囊高度变化。
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	// 起身时补偿胶囊高度变化。
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	// 在组件就绪后设置第一人称身体并初始化 GAS。
	virtual void PostInitializeComponents() override;
	// 等角色和控制器就绪后尝试激活出生能力。
	virtual void BeginPlay() override;
	// 控制器变化后更新 GAS 缓存的角色信息。
	virtual void NotifyControllerChanged() override;
	// 离开世界时回收初始能力和持续效果。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// 失去控制时重置调查员的操作状态。
	virtual void UnPossessed() override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|GAS")
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|GAS")
	TObjectPtr<UUWInvestigatorAttributeSet> Attributes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|GAS", meta=(AllowAbstract="false"))
	TSubclassOf<UUWGA_Sprint> SprintAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|GAS", meta=(AllowAbstract="false"))
	TSubclassOf<UUWGA_Crouch> CrouchAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|GAS", meta=(AllowAbstract="false"))
	TSubclassOf<UUWGA_Vault> VaultAbility;

	/** 在这里直接添加额外的能力和效果，三个移动能力保留独立的按键绑定。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|GAS")
	FUWInvestigatorAbilitySet InitialGrants;

	/** 可选的共用配置。能力同类时优先使用本蓝图配置，效果先应用表格再应用本蓝图。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|GAS", meta=(RowType="/Script/TheUnwrittenRules.UWInvestigatorAbilitySet"))
	FDataTableRowHandle SharedAbilitySet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="1"))
	float InitialMaxStamina = 100.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|Vault")
	TObjectPtr<UUWVaultComponent> VaultComponent;

	// The world mesh owns the pose. This local rendering pass copies and adjusts it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|View")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|View")
	TObjectPtr<USceneComponent> StanceRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|View")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Investigator|View", meta=(ClampMin="0.01"))
	float MouseSensitivity = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|View", meta=(ClampMin="0.05", Units="s"))
	float StanceBlendTime = 0.23f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="1", Units="cm/s"))
	float WalkSpeed = 240.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="1", Units="cm/s"))
	float SprintSpeed = 470.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="0.1", Units="s"))
	float SprintDuration = 6.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="0.1", Units="s"))
	float RecoveryDuration = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="0", Units="s"))
	float RecoveryDelay = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Movement", meta=(ClampMin="0.01", ClampMax="1"))
	float SprintRestartFraction = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Vault", meta=(ClampMin="40", Units="cm"))
	float VaultReach = 105.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Vault", meta=(ClampMin="40", Units="cm"))
	float VaultHeight = 95.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Vault", meta=(ClampMin="1", Units="cm"))
	float VaultDepth = 55.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Vault", meta=(ClampMin="0.1", Units="s"))
	float VaultDuration = 1.08f;

	// Optional view pitch during the reach. Set to zero for a level camera.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Vault", meta=(ClampMin="0", ClampMax="30", Units="deg"))
	float VaultLookDown = 21.f;

private:
	friend class AUWGameMode;
	friend class UUWGA_Sprint;
	friend class UUWGA_Vault;

	// 使用本角色的蓝图默认值初始化属性和移动能力。
	void InitializeInvestigatorGAS();
	// 授予移动能力和额外能力，再依次应用出生效果。
	void GrantInitialAbilitiesAndEffects();
	// 首次接管时只尝试一次标记为出生激活的能力。
	void ActivateStartupAbilities();
	// 检查按键、移动状态和冲刺资格。
	bool CanSprintNow() const;
	// 将生效中的移动速度应用给 CharacterMovement。
	void ApplyMovementSpeed(bool bSprint);
	// 响应改变移动速度的效果。
	void OnSpeedChanged(const FOnAttributeChangeData& Change);
	// 根据剩余体力同步力竭标签和恢复阈值。
	void OnStaminaChanged(const FOnAttributeChangeData& Change);
	// 在阻断标签出现时立即中止对应动作。
	void OnMovementBlocked(FGameplayTag Tag, int32 Count);

	FUWGrantedHandles Grants;
	TArray<FGameplayAbilitySpecHandle> PendingStartupAbilities;
	FGameplayAbilitySpecHandle SprintHandle;
	FGameplayAbilitySpecHandle CrouchHandle;
	FGameplayAbilitySpecHandle VaultHandle;
	FGameplayEffectSpecHandle StaminaDeltaSpec;

	// 标记调查员已死亡并停止移动与碰撞。
	void MarkConsumed();
	bool bConsumed = false;

	// 根据冲刺状态消耗或恢复体力并更新力竭状态。
	void UpdateStamina(float DeltaSeconds);
	// 平滑更新蹲伏进度和镜头高度。
	void UpdateStance(float DeltaSeconds);

	float StanceProgress = 0.f;
	float StanceHalfHeightDelta = 0.f;
	float RecoveryRemaining = 0.f;
	bool bSprintHeld = false;
	bool bOwnsExhaustionTag = false;
};
