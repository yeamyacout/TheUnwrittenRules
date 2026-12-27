#include "Player/UWInvestigatorCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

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
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->MaxStepHeight = 35.f;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.f);
}

void AUWInvestigatorCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);

	// Per-pawn mappings keep the prototype playable without requiring authored input assets.
	ExplorationContext = NewObject<UInputMappingContext>(this);
	UInputAction* MoveAction = NewObject<UInputAction>(ExplorationContext);
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	MoveAction->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	auto MapDirection = [this, MoveAction](FKey Key, bool bForwardAxis, bool bNegative)
	{
		auto& Mapping = ExplorationContext->MapKey(MoveAction, Key);
		if (bNegative)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(ExplorationContext));
		}
		if (bForwardAxis)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(ExplorationContext));
		}
	};
	MapDirection(EKeys::W, true, false);
	MapDirection(EKeys::S, true, true);
	MapDirection(EKeys::A, false, true);
	MapDirection(EKeys::D, false, false);
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Move);

	UInputAction* LookAction = NewObject<UInputAction>(ExplorationContext);
	LookAction->ValueType = EInputActionValueType::Axis2D;
	ExplorationContext->MapKey(LookAction, EKeys::Mouse2D);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ThisClass::Look);

	auto MapButton = [this](const FKey Key)
	{
		UInputAction* Action = NewObject<UInputAction>(ExplorationContext);
		ExplorationContext->MapKey(Action, Key);
		return Action;
	};
	UInputAction* Sprint = MapButton(EKeys::LeftShift);
	UInputAction* Duck = MapButton(EKeys::LeftControl);
	Input->BindAction(Sprint, ETriggerEvent::Started, this, &ThisClass::SetSprintHeld, true);
	Input->BindAction(Duck, ETriggerEvent::Started, this, &ThisClass::SetCrouchHeld, true);
	for (const ETriggerEvent Release : {ETriggerEvent::Completed, ETriggerEvent::Canceled})
	{
		Input->BindAction(Sprint, Release, this, &ThisClass::SetSprintHeld, false);
		Input->BindAction(Duck, Release, this, &ThisClass::SetCrouchHeld, false);
	}
	Input->BindAction(MapButton(EKeys::SpaceBar), ETriggerEvent::Started, this, &ThisClass::StartVault);
}

void AUWInvestigatorCharacter::PawnClientRestart()
{
	RemoveExplorationContext();
	Super::PawnClientRestart();
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr)
	{
		BoundSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
		if (BoundSubsystem.IsValid() && ExplorationContext)
		{
			BoundSubsystem->AddMappingContext(ExplorationContext, 0);
		}
	}
}

void AUWInvestigatorCharacter::RemoveExplorationContext()
{
	if (BoundSubsystem.IsValid() && ExplorationContext)
	{
		BoundSubsystem->RemoveMappingContext(ExplorationContext);
	}
	BoundSubsystem.Reset();
	bSprintHeld = false;
	UnCrouch();
}

void AUWInvestigatorCharacter::UnPossessed()
{
	RemoveExplorationContext();
	Super::UnPossessed();
}

void AUWInvestigatorCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveExplorationContext();
	Super::EndPlay(EndPlayReason);
}

void AUWInvestigatorCharacter::Move(const FInputActionValue& Value)
{
	if (bVaulting)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void AUWInvestigatorCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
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
	FirstPersonCamera->SetRelativeLocation(FVector(0, 0, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - 12.f));
}

void AUWInvestigatorCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	FirstPersonCamera->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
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
