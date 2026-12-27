#include "Player/UWInvestigatorCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

AUWInvestigatorCharacter::AUWInvestigatorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	BaseEyeHeight = 78.f;
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
	Movement->SetCrouchedHalfHeight(54.f);
	Movement->MaxWalkSpeedCrouched = 115.f;
	Movement->MaxStepHeight = 35.f;

	StanceRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StanceRoot"));
	StanceRoot->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(StanceRoot);
	FirstPersonCamera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.f);
}

void AUWInvestigatorCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AUWInvestigatorCharacter::UnPossessed()
{
	bSprintHeld = false;
	bSprinting = false;
	UnCrouch();
	Super::UnPossessed();
}

void AUWInvestigatorCharacter::MoveInvestigator(FVector2D Axis)
{
	if (bVaulting)
	{
		return;
	}
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void AUWInvestigatorCharacter::LookAround(FVector2D Axis)
{
	AddControllerYawInput(Axis.X * MouseSensitivity);
	AddControllerPitchInput(Axis.Y * MouseSensitivity);
}

void AUWInvestigatorCharacter::SetCrouchHeld(bool bHeld)
{
	if (!bHeld)
	{
		UnCrouch();
	}
	else if (!bVaulting)
	{
		Crouch();
	}
}

void AUWInvestigatorCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bVaulting)
	{
		AdvanceVault(DeltaSeconds);
	}
	UpdateStamina(DeltaSeconds);
}

void AUWInvestigatorCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	// The capsule already moved its center down. Offset only the pivot, preserving BP camera edits.
	StanceRoot->SetRelativeLocation(FVector(0, 0, -HalfHeightAdjust));
}

void AUWInvestigatorCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	StanceRoot->SetRelativeLocation(FVector::ZeroVector);
}

void AUWInvestigatorCharacter::UpdateStamina(float DeltaSeconds)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	// Holding Shift while stationary or pushing a solid wall costs nothing.
	bSprinting = bSprintHeld && !bExhausted && !bIsCrouched && !bVaulting
		&& Movement->IsMovingOnGround() && !Movement->GetCurrentAcceleration().IsNearlyZero()
		&& GetVelocity().SizeSquared2D() > 1.0;
	if (bSprinting)
	{
		Stamina = FMath::Max(0.f, Stamina - DeltaSeconds / SprintDuration);
		RecoveryRemaining = RecoveryDelay;
		if (Stamina <= 0.f)
		{
			bExhausted = true;
			bSprinting = false;
		}
	}
	else
	{
		const float RecoverySeconds = FMath::Max(0.f, DeltaSeconds - RecoveryRemaining);
		RecoveryRemaining = FMath::Max(0.f, RecoveryRemaining - DeltaSeconds);
		Stamina = FMath::Min(1.f, Stamina + RecoverySeconds / RecoveryDuration);
		if (Stamina >= SprintRestartFraction)
		{
			bExhausted = false;
		}
	}
	Movement->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;
}

bool AUWInvestigatorCharacter::TryVault()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bVaulting || bIsCrouched || Movement->bWantsToCrouch || !Movement->IsMovingOnGround())
	{
		return false;
	}

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const FVector Up = FVector::UpVector;
	const FVector Forward = GetActorForwardVector();
	const FVector Start = GetActorLocation();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Feet = Start - Up * HalfHeight;
	const FName Profile = Capsule->GetCollisionProfileName();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(InvestigatorVault), false, this);
	UWorld* World = GetWorld();

	// Require a reachable face and a walkable top. No free jump in open space.
	const FVector Probe = Feet + Up * (Movement->MaxStepHeight - 3.f);
	FHitResult Face;
	if (!World->LineTraceSingleByProfile(Face, Probe, Probe + Forward * VaultReach, Profile, Query)
		|| Face.bStartPenetrating || FVector::DotProduct(Face.ImpactNormal, Forward) > -0.6)
	{
		return false;
	}
	const FVector Edge = Feet + Forward * Face.Distance;
	const FVector TopProbe = Edge + Forward * 3.f;
	FHitResult Top;
	if (!World->LineTraceSingleByProfile(Top, TopProbe + Up * (VaultHeight + 1.f), TopProbe, Profile, Query)
		|| Top.bStartPenetrating || !Movement->IsWalkable(Top)
		|| Top.ImpactPoint.Z - Feet.Z > VaultHeight || Top.ImpactPoint.Z - Feet.Z < Movement->MaxStepHeight)
	{
		return false;
	}

	// The far side must offer a real floor at about the starting elevation.
	const FVector FarSide = Edge + Forward * (Capsule->GetScaledCapsuleRadius() + VaultDepth + 6.f);
	FHitResult Floor;
	if (!World->LineTraceSingleByProfile(Floor, FarSide + Up * VaultHeight, FarSide - Up * (Movement->MaxStepHeight + 3.f), Profile, Query)
		|| Floor.bStartPenetrating || !Movement->IsWalkable(Floor)
		|| FMath::Abs(Floor.ImpactPoint.Z - Feet.Z) > Movement->MaxStepHeight + 2.f)
	{
		return false;
	}

	// Preflight the whole capsule, including headroom and the descent onto the far side.
	const double Lift = Top.ImpactPoint.Z - Feet.Z + 6.0;
	VaultPath[0] = Start;
	VaultPath[1] = Start + Up * Lift;
	VaultPath[2] = FarSide + Up * (HalfHeight + Lift);
	VaultPath[3] = Floor.ImpactPoint + Up * (HalfHeight + 2.f);
	for (int32 Segment = 0; Segment < 3; ++Segment)
	{
		if (World->SweepTestByProfile(VaultPath[Segment], VaultPath[Segment + 1], FQuat::Identity,
			Profile, Capsule->GetCollisionShape(), Query))
		{
			return false;
		}
	}

	Movement->DisableMovement();
	VaultTime = 0.f;
	bVaulting = true;
	return true;
}

void AUWInvestigatorCharacter::AdvanceVault(float DeltaSeconds)
{
	// Visit every crossed waypoint even on long frames. Sweep again for moving obstacles.
	constexpr float Times[] = {0.f, 0.3f, 0.72f, 1.f};
	const float NextTime = FMath::Min(1.f, VaultTime + DeltaSeconds / VaultDuration);
	for (int32 Segment = 0; Segment < 3; ++Segment)
	{
		if (VaultTime >= Times[Segment + 1] || NextTime <= Times[Segment])
		{
			continue;
		}
		const float Alpha = FMath::SmoothStep(Times[Segment], Times[Segment + 1], NextTime);
		const FVector Target = FMath::Lerp(VaultPath[Segment], VaultPath[Segment + 1], Alpha);
		FHitResult Hit;
		SetActorLocation(Target, true, &Hit);
		if (Hit.bBlockingHit)
		{
			bVaulting = false;
			break;
		}
	}
	VaultTime = NextTime;
	if (!bVaulting || VaultTime >= 1.f)
	{
		bVaulting = false;
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}
