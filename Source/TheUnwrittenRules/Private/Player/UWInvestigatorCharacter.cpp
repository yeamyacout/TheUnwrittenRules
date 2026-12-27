#include "Player/UWInvestigatorCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

AUWInvestigatorCharacter::AUWInvestigatorCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	BaseEyeHeight = 78.f;
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = 240.f;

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
