#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UWVaultComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FUWVaultEnded, bool /* bInterrupted */);

UCLASS(ClassGroup=(Movement), meta=(DisplayName="Investigator Vault"))
class THEUNWRITTENRULES_API UUWVaultComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 由人物按原有的移动和镜头更新顺序驱动翻越。
	UUWVaultComponent();

	// 检查障碍、落点和手部支撑，成功时开始翻越。
	bool TryVault(float Reach, float MaxHeight, float MaxDepth, float DurationSeconds);

	// 沿已检查的路径移动胶囊，遇到动态障碍时提前结束。
	void AdvanceVault(float DeltaSeconds);

	// 调整全身网格并返回相对胶囊的镜头偏移。
	FVector UpdateVaultPose(float DeltaSeconds);

	// 在外部能力取消时恢复网格和移动方式。
	void CancelVault();

	FUWVaultEnded OnVaultEnded;

	// 判断当前是否正在翻越。
	bool IsVaulting() const { return bVaulting; }

	// 返回从起跨到落地的归一化进度。
	float GetProgress() const { return VaultTime; }

private:
	// 统一收尾并通知能力真实的翻越结果。
	void FinishVault(bool bInterrupted);

	float VaultDuration = 0.f;
	bool bVaulting = false;
	float VaultTime = 0.f;
	FVector VaultPath[4]{};
	FVector VaultGrip = FVector::ZeroVector;
	FTransform VaultMeshOrigin = FTransform::Identity;
	FQuat VaultFacing = FQuat::Identity;
	FQuat VaultStartFacing = FQuat::Identity;
	FQuat VaultBodyFacing = FQuat::Identity;
};
