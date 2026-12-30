#include "Player/UWInvestigatorAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Components/UWInteractionComponent.h"
#include "RootMotionModifier_SkewWarp.h"
#include "Player/UWInvestigatorCharacter.h"

// 检查翻越动画和运动曲线是否齐全。
bool UUWInvestigatorMotionSet::IsComplete() const
{
	return Vault && Vault->GetSkeleton() && Vault->GetPlayLength() > 0.f && !ReferenceGrip.IsZero()
		&& VaultRoot.GetRichCurveConst(0)->GetNumKeys() >= 2 && VaultHead.GetRichCurveConst(2)->GetNumKeys() >= 2
		&& VaultWarp.GetRichCurveConst(0)->GetNumKeys() >= 2;
}

// 按翻越进度采样动作曲线。
bool UUWInvestigatorMotionSet::SampleVault(float Phase, const FVector& Grip, const FVector& Landing,
	FVector& Body, FVector& View) const
{
	if (VaultRoot.GetRichCurveConst(0)->GetNumKeys() < 2)
	{
		return false;
	}

	// The hands stay anchored as the approach distance changes. Transfer the offset to the
	// landing after release, leaving the captured footwork intact during the plant.
	const FVector Warp = VaultWarp.GetValue(Phase);
	const FVector Root = VaultRoot.GetValue(Phase);
	const FVector End = VaultRoot.GetValue(1.f);
	Body = Root + Warp.Z * (Landing - End);
	Body.X += Warp.X * (Grip.X - ReferenceGrip.X);
	Body.Z += Warp.Y * (Grip.Z - ReferenceGrip.Y);

	// After the hands release, skew the captured arc to the measured landing. Work
	// in takeoff space so skipped frames and variable frame times do not accumulate
	// drift, and never send a second movement delta to CharacterMovement.
	constexpr float Release = 0.47f;
	constexpr float Contact = 0.68f;
	if (Phase > Release && Phase < Contact)
	{
		const FVector From = VaultRoot.GetValue(Release);
		const FVector Travel = VaultRoot.GetValue(Contact) - From;
		const FVector Plant(Grip.X - ReferenceGrip.X, 0.0, Grip.Z - ReferenceGrip.Y);
		const FVector Target = Travel + Landing - End - Plant;
		if (Travel.Dot(Target) > UE_SMALL_NUMBER)
		{
			const FVector Skew = URootMotionModifier_SkewWarp::WarpTranslation(
				FTransform::Identity, Root - From, Travel, Target);
			// Ease into the warp from the planted hands and out to the exact foot contact.
			Body = FMath::Lerp(Body, From + Plant + Skew, 4.0 * Warp.Z * (1.0 - Warp.Z));
		}
	}

	// Keep the camera independent of head rotation and filter the vertical impulse at contact.
	const FVector Head = VaultHead.GetValue(Phase);
	const double Weight = FMath::SmoothStep(0.0, 0.16, double(Phase)) * FMath::SmoothStep(0.0, 0.2, 1.0 - Phase);
	View = Body;
	// Delay the forward lean until the player has seen their hands reach for the top.
	const double Reach = FMath::SmoothStep(0.0, 0.16, double(Phase)) * (1.0 - FMath::SmoothStep(0.145, 0.315, double(Phase)));
	View.X += FMath::Lerp(Weight * Head.X * 0.72, -6.0, Reach);
	const double GroundZ = Landing.Z * Warp.Z;
	View.Z = GroundZ + Weight * (Body.Z + Head.Z - GroundZ) * 0.68;
	return true;
}

// 初始化调查员动画状态和运动匹配数据。
void UUWInvestigatorAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	InitializeMatching();
	CarryRightAlpha = CarryLeftAlpha = CarryAnimationAlpha = 0.f;
	CarryAnimation = nullptr;

	ActiveMotion = PreferredMotion.LoadSynchronous();
	if (!ActiveMotion || !ActiveMotion->IsComplete())
	{
		UE_LOG(LogTemp, Error, TEXT("%s: missing or incomplete Motion Set '%s'. Check LocalGASP and vault curves."),
			*GetPathName(), *PreferredMotion.ToString());
		ActiveMotion = nullptr;
	}
	VaultSequence = ActiveMotion ? ActiveMotion->Vault.Get() : nullptr;
}

// 根据角色运动和姿态更新动画参数。
void UUWInvestigatorAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const AUWInvestigatorCharacter* Player = Cast<AUWInvestigatorCharacter>(TryGetPawnOwner());
	if (!Player)
	{
		return;
	}

	UpdateMatching(*Player, DeltaSeconds);

	// 全身和第一人称动画都需要这两个权重。
	CrouchAlpha = Player->GetCrouchAlpha();
	UpdateVaultAnimation(*Player, DeltaSeconds);
	UpdateCarryPose(*Player, DeltaSeconds);
}

// 挂载物品只采样右臂动画，物理手柄只使用握点 IK。
void UUWInvestigatorAnimInstance::UpdateCarryPose(const AUWInvestigatorCharacter& Player, float DeltaSeconds)
{
	const auto* Interaction = Player.IsVaulting() || Player.IsConsumed() ? nullptr : Player.InteractionComponent.Get();
	float Reach = 0.f;
	if (UAnimSequence* Sequence = Interaction ? Interaction->GetHandAnimation(Reach) : nullptr)
	{
		CarryRightAlpha = CarryLeftAlpha = 0.f;
		const float Time = Reach * Sequence->GetPlayLength();
		CarryAnimationTime = CarryAnimation == Sequence
			? FMath::FInterpTo(CarryAnimationTime, Time, DeltaSeconds, 16.f) : Time;
		CarryAnimation = Sequence;
		CarryAnimationAlpha = FMath::FInterpConstantTo(CarryAnimationAlpha, 1.f, DeltaSeconds, 8.f);
		// Manny 网格的前方是 +Y，绕网格 X 轴转动整条手臂，保留序列里的肘腕和手指姿势。
		const double Pitch = FMath::Clamp(Player.GetControlRotation().GetNormalized().Pitch, -42., 45.);
		CarryArmRotation = FRotator(0., 0., -.70 * Pitch + 30. * CrouchAlpha);
		return;
	}

	FVector Right = FVector::ZeroVector;
	FVector Left = FVector::ZeroVector;
	bool bTwoHands = false;
	const bool bHeld = Interaction && Interaction->GetGripTargets(Right, Left, bTwoHands);
	// 放下后保留序列直到混合结束，换成物理手柄时立即让出右臂。
	CarryAnimationAlpha = bHeld ? 0.f : FMath::FInterpConstantTo(CarryAnimationAlpha, 0.f, DeltaSeconds, 8.f);
	if (CarryAnimationAlpha == 0.f) CarryAnimation = nullptr;
	if (bHeld)
	{
		CarryRightTarget = Right;
		if (bTwoHands)
		{
			CarryLeftTarget = Left;
		}
	}
	CarryRightAlpha = FMath::FInterpConstantTo(CarryRightAlpha, bHeld ? 1.f : 0.f, DeltaSeconds, 8.f);
	CarryLeftAlpha = FMath::FInterpConstantTo(CarryLeftAlpha, bHeld && bTwoHands ? 1.f : 0.f, DeltaSeconds, 8.f);
}

// 使用翻越组件的进度更新动作时间和混合权重。
void UUWInvestigatorAnimInstance::UpdateVaultAnimation(const AUWInvestigatorCharacter& Player, float DeltaSeconds)
{
	// Evaluate against the collision-checked movement clock, including long frames and interrupted vaults.
	if (Player.IsVaulting() && VaultSequence)
	{
		const float Phase = Player.GetVaultProgress();
		VaultSeconds = Phase * VaultSequence->GetPlayLength();
		VaultAlpha = FMath::SmoothStep(0.f, 0.14f, Phase) * FMath::SmoothStep(0.f, 0.14f, 1.f - Phase);
	}
	else
	{
		VaultAlpha = FMath::FInterpConstantTo(VaultAlpha, 0.f, DeltaSeconds, 12.f);
	}
}

// 根据全身动画的蹲伏与翻越权重调整第一人称站姿。
void UUWInvestigatorViewAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const USkeletalMeshComponent* ViewMesh = GetSkelMeshComponent();
	const auto* Parent = ViewMesh ? Cast<USkeletalMeshComponent>(ViewMesh->GetAttachParent()) : nullptr;
	const auto* Body = Parent ? Cast<UUWInvestigatorAnimInstance>(Parent->GetAnimInstance()) : nullptr;
	StandingWarp = Body ? (1.f - Body->VaultAlpha) * (1.f - Body->CrouchAlpha) : 1.f;
	// 在站姿修正后沿用全身持物动画的上臂朝向，让视角和滚轮输入立即生效。
	const bool bWasHolding = HeldArmAlpha > 0.f;
	HeldArmAlpha = Body ? Body->CarryAnimationAlpha * HoldStability : 0.f;
	if (HeldArmAlpha > 0.f)
	{
		const FTransform Arm = Parent->GetSocketTransform(TEXT("upperarm_r"), RTS_Component);
		const FRotator ViewOffset(0., -4. * StandingWarp, -10. * StandingWarp);
		HeldArmRotation = (ViewOffset.Quaternion() * Arm.GetRotation()).Rotator();

		// 站立时原有控制器已稳定肩点，蹲行时仅滤掉肩部在网格空间的小幅颠簸。
		const FVector Shoulder = Arm.GetLocation();
		const FVector Offset = bWasHolding ? (SmoothedShoulder - Shoulder).GetClampedToMaxSize(5.) : FVector::ZeroVector;
		const float CrouchWeight = FMath::SmoothStep(.8f, 1.f, Body->CrouchAlpha);
		HeldArmOffset = Offset * CrouchWeight * FMath::Exp(-.5 * DeltaSeconds);
		SmoothedShoulder = Shoulder + HeldArmOffset;
	}

	CarryRightAlpha = Body ? Body->CarryRightAlpha : 0.f;
	CarryLeftAlpha = Body ? Body->CarryLeftAlpha : 0.f;
	if (!Body || (CarryRightAlpha == 0.f && CarryLeftAlpha == 0.f))
	{
		return;
	}

	// 复制全身握点，再抵消第一人称视场角对手腕投影的影响。深度缩放不改变投影。
	CarryRightTarget = Body->CarryRightTarget;
	CarryLeftTarget = Body->CarryLeftTarget;
	const auto* Owner = ViewMesh->GetOwner();
	const auto* Camera = Owner ? Owner->FindComponentByClass<UCameraComponent>() : nullptr;
	if (Camera && Camera->bEnableFirstPersonFieldOfView)
	{
		FMinimalViewInfo View;
		View.Location = Camera->GetComponentLocation();
		View.Rotation = Camera->GetComponentRotation();
		View.FOV = Camera->FieldOfView;
		View.FirstPersonFOV = Camera->FirstPersonFieldOfView;
		CarryRightTarget = View.TransformFirstPersonToWorld(CarryRightTarget, true);
		CarryLeftTarget = View.TransformFirstPersonToWorld(CarryLeftTarget, true);
	}
}
