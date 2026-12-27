#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Curves/CurveVector.h"
#include "Engine/DataAsset.h"
#include "UWInvestigatorAnimInstance.generated.h"

class UAnimSequence;
class UBlendSpace;

/** A compatible set of in-place clips. Both Blend Spaces use direction in degrees on X. */
UCLASS(BlueprintType)
class THEUNWRITTENRULES_API UUWInvestigatorMotionSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// Y = 0 idle, 1 walk, 2 run.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion")
	TObjectPtr<UBlendSpace> Standing;

	// Y = 0 idle, 1 crouch walk.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion")
	TObjectPtr<UBlendSpace> Crouching;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion")
	TObjectPtr<UAnimSequence> Vault;

	// Ground speeds that match the authored strides at normal playback.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Stride", meta=(ClampMin="1", Units="cm/s"))
	float ReferenceWalkSpeed = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Stride", meta=(ClampMin="1", Units="cm/s"))
	float ReferenceSprintSpeed = 470.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Stride", meta=(ClampMin="1", Units="cm/s"))
	float ReferenceCrouchSpeed = 115.f;

	bool IsComplete() const;

	// Normalized clip time. Empty curves keep the authored in-place pose on the capsule.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Vault")
	FRuntimeVectorCurve VaultRoot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Vault")
	FRuntimeVectorCurve VaultHead;

	// X = reach correction, Y = height correction, Z = landing correction.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Vault")
	FRuntimeVectorCurve VaultWarp;

	// Distance to the hand plant and height of the rail in the reference animation, in cm.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion|Vault")
	FVector2D ReferenceGrip = FVector2D::ZeroVector;

	// Reconstruct only the visual motion. All inputs and outputs are relative to takeoff.
	bool SampleVault(float Phase, const FVector& Grip, const FVector& Landing,
		FVector& Body, FVector& View) const;
};

/** Game-thread snapshot for the investigator AnimGraph. Only the capsule drives gameplay movement. */
UCLASS(Transient, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// Assign the template set and the optional, locally licensed set in ABP_Investigator.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UUWInvestigatorMotionSet> DefaultMotion;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Animation")
	TSoftObjectPtr<UUWInvestigatorMotionSet> PreferredMotion;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UUWInvestigatorMotionSet> ActiveMotion;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UBlendSpace> StandingSpace;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UBlendSpace> CrouchingSpace;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	TObjectPtr<UAnimSequence> VaultSequence;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float DirectionDegrees = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float GroundGait = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float CrouchGait = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float StandingPlayRate = 1.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float CrouchPlayRate = 1.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float CrouchAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float VaultAlpha = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|Animation")
	float VaultSeconds = 0.f;
};

/** Attenuates the template's standing spine correction for already folded poses. */
UCLASS(Transient, Blueprintable)
class THEUNWRITTENRULES_API UUWInvestigatorViewAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Investigator|View")
	float StandingWarp = 1.f;
};
