#include "Player/UWInvestigatorCharacter.h"

#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/Abilities/Movement/UWGA_Sprint.h"
#include "Player/Abilities/Movement/UWGA_Crouch.h"
#include "Player/Abilities/Movement/UWGA_Vault.h"
#include "Player/Attributes/UWInvestigatorAttributeSet.h"
#include "Player/UWVaultComponent.h"

// 配置调查员的移动、第一人称镜头和全身网格。
AUWInvestigatorCharacter::AUWInvestigatorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Attributes = CreateDefaultSubobject<UUWInvestigatorAttributeSet>(TEXT("InvestigatorAttributes"));
	SprintAbility = UUWGA_Sprint::StaticClass();
	CrouchAbility = UUWGA_Crouch::StaticClass();
	VaultAbility = UUWGA_Vault::StaticClass();
	VaultComponent = CreateDefaultSubobject<UUWVaultComponent>(TEXT("VaultComponent"));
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

	// The mesh and the two AnimBP classes are assigned by BP_Investigator.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -92), FRotator(0, -90, 0));
	GetMesh()->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	FirstPersonMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	FirstPersonMesh->SetGenerateOverlapEvents(false);

	StanceRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StanceRoot"));
	StanceRoot->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(StanceRoot);
	FirstPersonCamera->SetRelativeLocation(FVector(17, 0, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.f);
	FirstPersonCamera->bEnableFirstPersonFieldOfView = true;
	FirstPersonCamera->bEnableFirstPersonScale = true;
	FirstPersonCamera->FirstPersonFieldOfView = 84.f;
	FirstPersonCamera->FirstPersonScale = 0.65f;
}

// 在组件就绪后设置第一人称身体并初始化 GAS。
void AUWInvestigatorCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Only hide the head of the local view, leaving the world body and shadow intact.
	if (FirstPersonMesh->GetSkeletalMeshAsset())
	{
		FirstPersonMesh->HideBoneByName(TEXT("neck_01"), PBO_None);
	}
	if (GetWorld()->IsGameWorld())
	{
		InitializeInvestigatorGAS();
	}
}

// 标记调查员已死亡并停止移动与碰撞。
void AUWInvestigatorCharacter::MarkConsumed()
{
	bConsumed = true;
	DisableInput(Cast<APlayerController>(GetController()));
	ConsumeMovementInputVector();
	bSprintHeld = false;
	Abilities->AddLooseGameplayTag(UWGameplayTags::State::Investigator::Dead);
	Abilities->CancelAllAbilities();
	// A vault advances in character Tick, independently of the movement component.
	SetActorTickEnabled(false);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
}

// 失去控制时重置调查员的操作状态。
void AUWInvestigatorCharacter::UnPossessed()
{
	bSprintHeld = false;
	FUWGrantedHandles::CancelIfActive(*Abilities, SprintHandle);
	FUWGrantedHandles::CancelIfActive(*Abilities, CrouchHandle);
	FUWGrantedHandles::CancelIfActive(*Abilities, VaultHandle);
	Super::UnPossessed();
}

// 将移动输入转换为角色的前后和左右移动。
void AUWInvestigatorCharacter::MoveInvestigator(FVector2D Axis)
{
	if (IsVaulting())
	{
		return;
	}
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

// 根据视角输入调整水平朝向和俯仰角。
void AUWInvestigatorCharacter::LookAround(FVector2D Axis)
{
	AddControllerYawInput(Axis.X * MouseSensitivity);
	AddControllerPitchInput(Axis.Y * MouseSensitivity);
}

// 每帧更新调查员的体力、姿态和翻越过程。
void AUWInvestigatorCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	VaultComponent->AdvanceVault(DeltaSeconds);
	if (HasAuthority() && !bConsumed)
	{
		UpdateStamina(DeltaSeconds);
	}
	UpdateStance(DeltaSeconds);
}

// 翻越时根据当前视角平滑调整镜头下俯角度。
void AUWInvestigatorCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (IsVaulting() && FirstPersonCamera->IsActive())
	{
		const float VaultTime = GetVaultProgress();
		const float Reach = FMath::SmoothStep(0.f, 0.2f, VaultTime) * (1.f - FMath::SmoothStep(0.25f, 0.62f, VaultTime));
		const double Pitch = FRotator::NormalizeAxis(OutResult.Rotation.Pitch);
		const double Weight = FMath::Clamp((Pitch + 80.0) / 40.0, 0.0, 1.0);
		OutResult.Rotation.Pitch = Pitch - Weight * VaultLookDown * Reach;
	}
}

// 进入蹲伏时补偿胶囊高度变化。
void AUWInvestigatorCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	Abilities->AddLooseGameplayTag(UWGameplayTags::State::Investigator::Crouching);
	StanceHalfHeightDelta = HalfHeightAdjust;
	UpdateStance(0.f);
}

// 起身时补偿胶囊高度变化。
void AUWInvestigatorCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	Abilities->RemoveLooseGameplayTag(UWGameplayTags::State::Investigator::Crouching);
	UpdateStance(0.f);
}

// 平滑更新蹲伏进度和镜头高度。
void AUWInvestigatorCharacter::UpdateStance(float DeltaSeconds)
{
	// Cancel the instantaneous capsule recentering; the camera follows the same curve as the body.
	const float BlendTime = IsVaulting() ? FMath::Min(StanceBlendTime, VaultDuration * 0.12f) : StanceBlendTime;
	StanceProgress = FMath::FInterpConstantTo(StanceProgress, bIsCrouched ? 1.f : 0.f,
		DeltaSeconds, 1.f / FMath::Max(BlendTime, 0.05f));
	const float CapsuleOffset = bIsCrouched ? StanceHalfHeightDelta : 0.f;
	FVector Offset(0, 0, CapsuleOffset - 2.f * StanceHalfHeightDelta * GetCrouchAlpha());
	Offset += VaultComponent->UpdateVaultPose(DeltaSeconds);
	if (bIsCrouched && StanceProgress < 1.f && IsLocallyControlled())
	{
		// The capsule may fit underneath an opening before the blended eyes do.
		const FVector Start = GetActorLocation();
		const FVector Eye = GetActorTransform().TransformPosition(Offset + FirstPersonCamera->GetRelativeLocation());
		FHitResult Ceiling;
		if (GetWorld()->SweepSingleByChannel(Ceiling, Start, Eye, FQuat::Identity, ECC_Camera,
			FCollisionShape::MakeSphere(10.f), FCollisionQueryParams(SCENE_QUERY_STAT(InvestigatorEye), false, this)))
		{
			Offset += GetActorQuat().UnrotateVector(Ceiling.Location - Eye);
		}
	}
	StanceRoot->SetRelativeLocation(Offset);
}

// 按当前速度属性归一化备用动画的站立步态。
float AUWInvestigatorCharacter::GetGait(float Speed) const
{
	const float Walk = FMath::Max(1.f, Attributes->GetWalkSpeed());
	if (Speed <= Walk)
	{
		return Speed / Walk;
	}
	return 1.f + FMath::Clamp((Speed - Walk) / FMath::Max(1.f, Attributes->GetSprintSpeed() - Walk), 0.f, 1.f);
}

// 返回翻越组件的运行状态。
bool AUWInvestigatorCharacter::IsVaulting() const
{
	return VaultComponent->IsVaulting();
}

// 让镜头和动画共享翻越组件的进度。
float AUWInvestigatorCharacter::GetVaultProgress() const
{
	return VaultComponent->GetProgress();
}
