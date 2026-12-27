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

	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Investigator|View")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Investigator|View", meta=(ClampMin="0.01"))
	float MouseSensitivity = 1.f;

private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void RemoveExplorationContext();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ExplorationContext;

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> BoundSubsystem;
};
