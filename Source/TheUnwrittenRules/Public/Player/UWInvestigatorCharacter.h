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
	AUWInvestigatorCharacter();

	UFUNCTION(BlueprintPure, Category="Investigator|View")
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

	UFUNCTION(BlueprintPure, Category="Investigator|View")
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	void SetSprintHeld(bool bHeld) { bSprintHeld = bHeld; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetStaminaFraction() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsSprinting() const { return bSprinting; }

	// The mesh can update before Tick recomputes bSprinting on landing or after a vault.
	bool HasSprintIntent() const { return bSprintHeld && !bExhausted && !bIsCrouched && !bVaulting; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsVaulting() const { return bVaulting; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetVaultProgress() const { return VaultTime; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetCrouchAlpha() const { return FMath::SmoothStep(0.f, 1.f, StanceProgress); }

	// One unit per gait, independent of Blueprint speed changes.
	float GetGait(float Speed) const;

	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	bool TryVault();

	UFUNCTION(BlueprintPure, Category="Investigator")
	bool IsConsumed() const { return bConsumed; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void PostInitializeComponents() override;
	virtual void UnPossessed() override;

protected:
	// BP_Investigator routes the Enhanced Input events to these intent handlers.
	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void MoveInvestigator(FVector2D Axis);

	UFUNCTION(BlueprintCallable, Category="Investigator|Input")
	void LookAround(FVector2D Axis);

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
	void MarkConsumed();
	bool bConsumed = false;

	void AdvanceVault(float DeltaSeconds);
	void UpdateStamina(float DeltaSeconds);
	void UpdateStance(float DeltaSeconds);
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
