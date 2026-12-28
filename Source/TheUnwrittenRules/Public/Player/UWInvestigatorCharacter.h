#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "UWInvestigatorCharacter.generated.h"

class UCameraComponent;
class USceneComponent;
class USkeletalMeshComponent;

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWInvestigatorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	// 配置调查员的移动、第一人称镜头和全身网格。
	AUWInvestigatorCharacter();

	// 返回第一人称摄像机组件。
	UFUNCTION(BlueprintPure, Category="Investigator|View")
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

	// 返回第一人称视角使用的身体网格组件。
	UFUNCTION(BlueprintPure, Category="Investigator|View")
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	// 记录玩家是否按住冲刺键。
	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	void SetSprintHeld(bool bHeld) { bSprintHeld = bHeld; }

	// 返回当前剩余体力的比例。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetStaminaFraction() const { return Stamina; }

	// 判断调查员是否正在冲刺。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsSprinting() const { return bSprinting; }

	// 判断玩家是否按住冲刺键且当前姿态和体力允许冲刺。
	// The mesh can update before Tick recomputes bSprinting on landing or after a vault.
	bool HasSprintIntent() const { return bSprintHeld && !bExhausted && !bIsCrouched && !bVaulting; }

	// 判断调查员是否正在翻越障碍。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsVaulting() const { return bVaulting; }

	// 返回当前翻越动作的进度。
	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetVaultProgress() const { return VaultTime; }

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
	// 在组件就绪后完成第一人称身体的显示设置。
	virtual void PostInitializeComponents() override;
	// 失去控制时重置调查员的操作状态。
	virtual void UnPossessed() override;

protected:
	// 将移动输入转换为角色的前后和左右移动。
	// BP_Investigator routes the Enhanced Input events to these intent handlers.
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void MoveInvestigator(FVector2D Axis);

	// 根据视角输入调整水平朝向和俯仰角。
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void LookAround(FVector2D Axis);

	// 根据按键状态请求蹲下或起身。
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void SetCrouchHeld(bool bHeld);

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
	// 标记调查员已死亡并停止移动与碰撞。
	void MarkConsumed();
	bool bConsumed = false;

	// 推进翻越动作并在结束时恢复常规移动。
	void AdvanceVault(float DeltaSeconds);
	// 根据冲刺状态消耗或恢复体力并更新力竭状态。
	void UpdateStamina(float DeltaSeconds);
	// 平滑更新蹲伏进度和镜头高度。
	void UpdateStance(float DeltaSeconds);
	// 根据翻越进度更新身体和镜头的位置。
	FVector UpdateVaultPose(float DeltaSeconds);

	float StanceProgress = 0.f;
	float StanceHalfHeightDelta = 0.f;
	float Stamina = 1.f;
	float RecoveryRemaining = 0.f;
	bool bSprintHeld = false;
	bool bSprinting = false;
	bool bExhausted = false;

	bool bVaulting = false;
	float VaultTime = 0.f;
	FVector VaultPath[4]{};
	FVector VaultGrip = FVector::ZeroVector;
	FTransform VaultMeshOrigin = FTransform::Identity;
	FQuat VaultFacing = FQuat::Identity;
	FQuat VaultStartFacing = FQuat::Identity;
	FQuat VaultBodyFacing = FQuat::Identity;
};
