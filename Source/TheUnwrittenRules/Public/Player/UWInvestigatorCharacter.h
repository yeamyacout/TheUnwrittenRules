#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "UWInvestigatorCharacter.generated.h"

class UCameraComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
struct FInputActionValue;

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWInvestigatorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AUWInvestigatorCharacter();

	UFUNCTION(BlueprintPure, Category="Investigator|View")
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	void SetSprintHeld(bool bHeld) { bSprintHeld = bHeld; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	float GetStaminaFraction() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsSprinting() const { return bSprinting; }

	UFUNCTION(BlueprintPure, Category="Investigator|Movement")
	bool IsVaulting() const { return bVaulting; }

	UFUNCTION(BlueprintCallable, Category="Investigator|Movement")
	bool TryVault();

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|View")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Investigator|View", meta=(ClampMin="0.01"))
	float MouseSensitivity = 1.f;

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
	float VaultDuration = 0.65f;

private:
	void SetCrouchHeld(bool bHeld);
	void StartVault() { TryVault(); }
	void AdvanceVault(float DeltaSeconds);
	void UpdateStamina(float DeltaSeconds);
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void RemoveExplorationContext();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ExplorationContext;

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> BoundSubsystem;

	float Stamina = 1.f;
	float RecoveryRemaining = 0.f;
	bool bSprintHeld = false;
	bool bSprinting = false;
	bool bExhausted = false;

	bool bVaulting = false;
	float VaultTime = 0.f;
	FVector VaultPath[4]{};
};
