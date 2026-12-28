#include "Player/UWInvestigatorCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/UWInvestigatorAnimInstance.h"

// 配置调查员的移动、第一人称镜头和全身网格。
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

// 在组件就绪后完成第一人称身体的显示设置。
void AUWInvestigatorCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Only hide the head of the local view, leaving the world body and shadow intact.
	if (FirstPersonMesh->GetSkeletalMeshAsset())
	{
		FirstPersonMesh->HideBoneByName(TEXT("neck_01"), PBO_None);
	}
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

// 标记调查员已死亡并停止移动与碰撞。
void AUWInvestigatorCharacter::MarkConsumed()
{
	bConsumed = true;
	DisableInput(Cast<APlayerController>(GetController()));
	ConsumeMovementInputVector();
	bSprintHeld = bSprinting = false;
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
	bSprinting = false;
	UnCrouch();
	Super::UnPossessed();
}

// 将移动输入转换为角色的前后和左右移动。
void AUWInvestigatorCharacter::MoveInvestigator(FVector2D Axis)
{
	if (bVaulting)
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

// 根据按键状态请求蹲下或起身。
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

// 每帧更新调查员的体力、姿态和翻越过程。
void AUWInvestigatorCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bVaulting)
	{
		AdvanceVault(DeltaSeconds);
	}
	UpdateStamina(DeltaSeconds);
	UpdateStance(DeltaSeconds);
}

// 翻越时根据当前视角平滑调整镜头下俯角度。
void AUWInvestigatorCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (bVaulting && FirstPersonCamera->IsActive())
	{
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
	StanceHalfHeightDelta = HalfHeightAdjust;
	UpdateStance(0.f);
}

// 起身时补偿胶囊高度变化。
void AUWInvestigatorCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	UpdateStance(0.f);
}

// 平滑更新蹲伏进度和镜头高度。
void AUWInvestigatorCharacter::UpdateStance(float DeltaSeconds)
{
	// Cancel the instantaneous capsule recentering; the camera follows the same curve as the body.
	const float BlendTime = bVaulting ? FMath::Min(StanceBlendTime, VaultDuration * 0.12f) : StanceBlendTime;
	StanceProgress = FMath::FInterpConstantTo(StanceProgress, bIsCrouched ? 1.f : 0.f,
		DeltaSeconds, 1.f / FMath::Max(BlendTime, 0.05f));
	const float CapsuleOffset = bIsCrouched ? StanceHalfHeightDelta : 0.f;
	FVector Offset(0, 0, CapsuleOffset - 2.f * StanceHalfHeightDelta * GetCrouchAlpha());
	if (bVaulting)
	{
		Offset += UpdateVaultPose(DeltaSeconds);
	}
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

// 返回调查员当前的移动步态。
float AUWInvestigatorCharacter::GetGait(float Speed) const
{
	if (Speed <= WalkSpeed)
	{
		return Speed / FMath::Max(1.f, WalkSpeed);
	}
	return 1.f + FMath::Clamp((Speed - WalkSpeed) / FMath::Max(1.f, SprintSpeed - WalkSpeed), 0.f, 1.f);
}

// 根据冲刺状态消耗或恢复体力并更新力竭状态。
void AUWInvestigatorCharacter::UpdateStamina(float DeltaSeconds)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	// Holding Shift while stationary or pushing a solid wall costs nothing.
	bSprinting = HasSprintIntent()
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

// 检查障碍物、净空和落点，条件满足时开始翻越。
bool AUWInvestigatorCharacter::TryVault()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bVaulting || bIsCrouched || Movement->bWantsToCrouch || !Movement->IsMovingOnGround())
	{
		return false;
	}

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const FVector Up = FVector::UpVector;
	const FVector Aim = GetActorForwardVector();
	const FVector Start = GetActorLocation();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Feet = Start - Up * HalfHeight;
	const FName Profile = Capsule->GetCollisionProfileName();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(InvestigatorVault), false, this);
	UWorld* World = GetWorld();

	// Require a reachable face and a walkable top. No free jump in open space.
	const FVector Probe = Feet + Up * (Movement->MaxStepHeight - 3.f);
	FHitResult Face;
	if (!World->LineTraceSingleByProfile(Face, Probe, Probe + Aim * VaultReach, Profile, Query)
		|| Face.bStartPenetrating || FVector::DotProduct(Face.ImpactNormal, Aim) > -0.6)
	{
		return false;
	}
	// Align both hands and the direction of travel with the surface, even on an oblique approach.
	const FVector Forward = -Face.ImpactNormal.GetSafeNormal2D();
	const double Approach = FVector::DotProduct(Face.ImpactPoint - Feet, Forward);
	const FVector Edge = Feet + Forward * Approach;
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

	// Locate the middle of the top surface rather than assuming a particular map or rail width.
	FHitResult Back;
	const FVector Front = Edge + Up * (Top.ImpactPoint.Z - Feet.Z - 2.f);
	const bool bFoundBack = World->LineTraceSingleByProfile(Back, Front + Forward * (VaultDepth + 1.f), Front, Profile, Query)
		&& !Back.bStartPenetrating && Back.GetComponent() == Face.GetComponent();
	const double Inset = bFoundBack ? 0.5 * FVector::Dist2D(Front, Back.ImpactPoint) : 3.0;
	// Both palms need support. Reject a blocked corner or the unsupported end of a railing.
	const FVector Grip = Front + Forward * Inset;
	const FVector Across = FVector::CrossProduct(Up, Forward);
	for (const float Side : {-29.f, 29.f})
	{
		const FVector Hand = Grip + Side * Across;
		FHitResult Support;
		if (!World->LineTraceSingleByProfile(Support, Hand + Up * 8.f, Hand - Up * 4.f, Profile, Query)
			|| Support.bStartPenetrating || !Movement->IsWalkable(Support)
			|| FMath::Abs(Support.ImpactPoint.Z - Top.ImpactPoint.Z) > 4.0)
		{
			return false;
		}
	}
	VaultStartFacing = VaultBodyFacing = GetActorQuat();
	VaultFacing = Forward.ToOrientationQuat();
	VaultMeshOrigin = GetMesh()->GetRelativeTransform();
	VaultGrip = FVector(Approach + Inset, 0, Top.ImpactPoint.Z - GetMesh()->GetComponentLocation().Z);

	Movement->DisableMovement();
	VaultTime = 0.f;
	bVaulting = true;
	return true;
}

// 根据翻越进度更新身体和镜头的位置。
FVector AUWInvestigatorCharacter::UpdateVaultPose(float DeltaSeconds)
{
	// Turn the body toward the rail for the plant. Return to the player's facing at a bounded
	// angular speed after release, even if the view crosses the +/-180 degree seam.
	if (VaultTime < 0.68f)
	{
		VaultBodyFacing = FQuat::Slerp(VaultStartFacing, VaultFacing, FMath::SmoothStep(0.f, 0.2f, VaultTime));
	}
	else
	{
		const float TurnSpeed = 200.f / (0.32f * FMath::Max(0.1f, VaultDuration));
		const float Heading = FMath::FixedTurn(VaultBodyFacing.Rotator().Yaw, GetActorRotation().Yaw, TurnSpeed * DeltaSeconds);
		VaultBodyFacing = FRotator(0, Heading, 0).Quaternion();
	}
	const FQuat Inverse = GetActorQuat().Inverse();
	const FQuat Rotation = Inverse * VaultBodyFacing * VaultMeshOrigin.GetRotation();
	const auto* Anim = Cast<UUWInvestigatorAnimInstance>(GetMesh()->GetAnimInstance());
	FVector Body, View;
	const FVector Landing = VaultFacing.UnrotateVector(VaultPath[3] - VaultPath[0]);
	if (!Anim || !Anim->ActiveMotion || !Anim->ActiveMotion->SampleVault(VaultTime, VaultGrip, Landing, Body, View))
	{
		GetMesh()->SetRelativeRotation(Rotation);
		return FVector::ZeroVector;
	}

	// Keep the swept capsule authoritative. Both visual offsets are absolute from takeoff.
	const FQuat ToLocal = Inverse * VaultFacing;
	const FVector Origin = Inverse.RotateVector(VaultPath[0] - GetActorLocation());
	GetMesh()->SetRelativeLocationAndRotation(Origin + ToLocal.RotateVector(Body) + VaultMeshOrigin.GetLocation(), Rotation);
	return Origin + ToLocal.RotateVector(View);
}

// 推进翻越动作并在结束时恢复常规移动。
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
		GetMesh()->SetRelativeTransform(VaultMeshOrigin);
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}
