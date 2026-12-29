#include "Player/UWVaultComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/UWInvestigatorAnimInstance.h"

namespace UW::Vault
{
	// 只在一次起跨检测期间保留碰撞查询和障碍物数据。
	struct FVaultProbe
	{
		// 使用人物的碰撞配置并忽略人物自身。
		explicit FVaultProbe(const ACharacter& Character)
			: World(*Character.GetWorld())
			, Movement(*Character.GetCharacterMovement())
			, Capsule(*Character.GetCapsuleComponent())
			, Profile(Capsule.GetCollisionProfileName())
			, Query(SCENE_QUERY_STAT(InvestigatorVault), false, &Character)
			, Start(Character.GetActorLocation())
			, HalfHeight(Capsule.GetScaledCapsuleHalfHeight())
			, Feet(Start - FVector::UpVector * HalfHeight)
		{
		}

		// 从人物前方寻找可达的正面和可站立的顶部。
		bool FindObstacle(const FVector& Aim, float Reach, float MaxHeight)
		{
			const FVector Probe = Feet + FVector::UpVector * (Movement.MaxStepHeight - 3.f);
			if (!World.LineTraceSingleByProfile(Face, Probe, Probe + Aim * Reach, Profile, Query)
				|| Face.bStartPenetrating || FVector::DotProduct(Face.ImpactNormal, Aim) > -0.6)
			{
				return false;
			}

			// 斜向接近时沿障碍物法线翻越。
			Forward = -Face.ImpactNormal.GetSafeNormal2D();
			Approach = FVector::DotProduct(Face.ImpactPoint - Feet, Forward);
			Edge = Feet + Forward * Approach;
			const FVector ProbeTop = Edge + Forward * 3.f;
			FHitResult Top;
			if (!World.LineTraceSingleByProfile(Top, ProbeTop + FVector::UpVector * (MaxHeight + 1.f), ProbeTop, Profile, Query)
				|| Top.bStartPenetrating || !Movement.IsWalkable(Top))
			{
				return false;
			}
			TopZ = Top.ImpactPoint.Z;
			return TopZ - Feet.Z <= MaxHeight && TopZ - Feet.Z >= Movement.MaxStepHeight;
		}

		// 寻找落脚点并用完整胶囊检查上升、跨越和下降三段净空。
		bool BuildPath(float MaxHeight, float MaxDepth, FVector (&Path)[4]) const
		{
			const FVector Up = FVector::UpVector;
			const FVector FarSide = Edge + Forward * (Capsule.GetScaledCapsuleRadius() + MaxDepth + 6.f);
			FHitResult Floor;
			if (!World.LineTraceSingleByProfile(Floor, FarSide + Up * MaxHeight,
				FarSide - Up * (Movement.MaxStepHeight + 3.f), Profile, Query)
				|| Floor.bStartPenetrating || !Movement.IsWalkable(Floor)
				|| FMath::Abs(Floor.ImpactPoint.Z - Feet.Z) > Movement.MaxStepHeight + 2.f)
			{
				return false;
			}

			const double Lift = TopZ - Feet.Z + 6.0;
			Path[0] = Start;
			Path[1] = Start + Up * Lift;
			Path[2] = FarSide + Up * (HalfHeight + Lift);
			Path[3] = Floor.ImpactPoint + Up * (HalfHeight + 2.f);
			const FCollisionShape Shape = Capsule.GetCollisionShape();
			for (int32 Segment = 0; Segment < 3; ++Segment)
			{
				if (World.SweepTestByProfile(Path[Segment], Path[Segment + 1], FQuat::Identity, Profile, Shape, Query))
				{
					return false;
				}
			}
			return true;
		}

		// 测量顶部厚度并确认左右手都能落在支撑面上。
		bool FindHandSupport(float MaxDepth, double MeshZ, FVector& OutGrip) const
		{
			const FVector Up = FVector::UpVector;
			const FVector Front = Edge + Up * (TopZ - Feet.Z - 2.f);
			FHitResult Back;
			const bool bFoundBack = World.LineTraceSingleByProfile(Back, Front + Forward * (MaxDepth + 1.f), Front, Profile, Query)
				&& !Back.bStartPenetrating && Back.GetComponent() == Face.GetComponent();
			const double Inset = bFoundBack ? 0.5 * FVector::Dist2D(Front, Back.ImpactPoint) : 3.0;
			const FVector Grip = Front + Forward * Inset;
			const FVector Across = FVector::CrossProduct(Up, Forward);
			for (const float Side : {-29.f, 29.f})
			{
				const FVector Hand = Grip + Side * Across;
				FHitResult Support;
				if (!World.LineTraceSingleByProfile(Support, Hand + Up * 8.f, Hand - Up * 4.f, Profile, Query)
					|| Support.bStartPenetrating || !Movement.IsWalkable(Support)
					|| FMath::Abs(Support.ImpactPoint.Z - TopZ) > 4.0)
				{
					return false;
				}
			}
			OutGrip = FVector(Approach + Inset, 0, TopZ - MeshZ);
			return true;
		}

		UWorld& World;
		const UCharacterMovementComponent& Movement;
		const UCapsuleComponent& Capsule;
		const FName Profile;
		const FCollisionQueryParams Query;
		const FVector Start;
		const float HalfHeight;
		const FVector Feet;
		FHitResult Face;
		FVector Forward;
		FVector Edge;
		double Approach = 0.0;
		double TopZ = 0.0;
	};
}

// 由人物 Tick 推进翻越，不创建额外的组件 Tick。
UUWVaultComponent::UUWVaultComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

// 所有检测通过后锁定本轮路径、朝向和初始身体姿势。
bool UUWVaultComponent::TryVault(float Reach, float MaxHeight, float MaxDepth, float DurationSeconds)
{
	ACharacter* Character = GetOwner<ACharacter>();
	if (bVaulting || !Character || Character->bIsCrouched || !Character->GetMesh())
	{
		return false;
	}

	const auto* Anim = Cast<UUWInvestigatorAnimInstance>(Character->GetMesh()->GetAnimInstance());
	if (!Anim || !Anim->ActiveMotion)
	{
		return false;
	}
	if (!FMath::IsFinite(DurationSeconds) || DurationSeconds < 0.1f)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: invalid VaultDuration %g."), *Character->GetPathName(), DurationSeconds);
		return false;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!Movement || Movement->bWantsToCrouch || !Movement->IsMovingOnGround())
	{
		return false;
	}

	UW::Vault::FVaultProbe Probe(*Character);
	if (!Probe.FindObstacle(Character->GetActorForwardVector(), Reach, MaxHeight)
		|| !Probe.BuildPath(MaxHeight, MaxDepth, VaultPath)
		|| !Probe.FindHandSupport(MaxDepth, Character->GetMesh()->GetComponentLocation().Z, VaultGrip))
	{
		return false;
	}

	VaultStartFacing = VaultBodyFacing = Character->GetActorQuat();
	VaultFacing = Probe.Forward.ToOrientationQuat();
	VaultMeshOrigin = Character->GetMesh()->GetRelativeTransform();
	VaultDuration = DurationSeconds;
	Movement->DisableMovement();
	VaultTime = 0.f;
	bVaulting = true;
	return true;
}

// 根据翻越进度更新身体和镜头的位置。
FVector UUWVaultComponent::UpdateVaultPose(float DeltaSeconds)
{
	if (!bVaulting)
	{
		return FVector::ZeroVector;
	}

	ACharacter* Character = GetOwner<ACharacter>();
	USkeletalMeshComponent* Mesh = Character->GetMesh();
	// Turn the body toward the rail for the plant. Return to the player's facing at a bounded
	// angular speed after release, even if the view crosses the +/-180 degree seam.
	if (VaultTime < 0.68f)
	{
		VaultBodyFacing = FQuat::Slerp(VaultStartFacing, VaultFacing, FMath::SmoothStep(0.f, 0.2f, VaultTime));
	}
	else
	{
		const float TurnSpeed = 200.f / (0.32f * VaultDuration);
		const float Heading = FMath::FixedTurn(VaultBodyFacing.Rotator().Yaw, Character->GetActorRotation().Yaw, TurnSpeed * DeltaSeconds);
		VaultBodyFacing = FRotator(0, Heading, 0).Quaternion();
	}
	const FQuat Inverse = Character->GetActorQuat().Inverse();
	const FQuat Rotation = Inverse * VaultBodyFacing * VaultMeshOrigin.GetRotation();
	const auto* Anim = Cast<UUWInvestigatorAnimInstance>(Mesh->GetAnimInstance());
	FVector Body, View;
	const FVector Landing = VaultFacing.UnrotateVector(VaultPath[3] - VaultPath[0]);
	if (!Anim || !Anim->ActiveMotion || !Anim->ActiveMotion->SampleVault(VaultTime, VaultGrip, Landing, Body, View))
	{
		Mesh->SetRelativeRotation(Rotation);
		return FVector::ZeroVector;
	}

	// Keep the swept capsule authoritative. Both visual offsets are absolute from takeoff.
	const FQuat ToLocal = Inverse * VaultFacing;
	const FVector Origin = Inverse.RotateVector(VaultPath[0] - Character->GetActorLocation());
	Mesh->SetRelativeLocationAndRotation(Origin + ToLocal.RotateVector(Body) + VaultMeshOrigin.GetLocation(), Rotation);
	return Origin + ToLocal.RotateVector(View);
}

// 推进翻越动作并在结束时恢复常规移动。
void UUWVaultComponent::AdvanceVault(float DeltaSeconds)
{
	if (!bVaulting)
	{
		return;
	}

	ACharacter* Character = GetOwner<ACharacter>();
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
		Character->SetActorLocation(Target, true, &Hit);
		// 位置变化可能同步触发重叠事件并取消本轮翻越。
		if (!bVaulting)
		{
			return;
		}
		if (Hit.bBlockingHit)
		{
			FinishVault(true);
			return;
		}
	}
	VaultTime = NextTime;
	if (VaultTime >= 1.f)
	{
		FinishVault(false);
	}
}

// 在外部能力取消时恢复网格和移动方式。
void UUWVaultComponent::CancelVault()
{
	if (bVaulting)
	{
		FinishVault(true);
	}
}

// 先恢复身体姿势和移动方式，再通知 GAS 结束能力。
void UUWVaultComponent::FinishVault(bool bInterrupted)
{
	bVaulting = false;
	ACharacter* Character = GetOwner<ACharacter>();
	Character->GetMesh()->SetRelativeTransform(VaultMeshOrigin);
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	OnVaultEnded.Broadcast(bInterrupted);
}
