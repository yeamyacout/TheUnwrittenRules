#include "Anomalies/Base/UWAnomalyCharacter.h"

#include "AbilitySystemComponent.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "IAnimationBudgetAllocator.h"
#include "SkeletalMeshComponentBudgeted.h"

// 配置移动型怪异的转向、AI 和能力组件。
AUWAnomalyCharacter::AUWAnomalyCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<USkeletalMeshComponentBudgeted>(ACharacter::MeshComponentName))
{
	// 由角色在初始化怪异之前显式注册，避免关卡内预置角色的首次评分早于延迟注册。
	CastChecked<USkeletalMeshComponentBudgeted>(GetMesh())->SetAutoRegisterWithBudgetAllocator(false);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	// 由刚体接触处理碰撞，角色移动不额外向轻物品施加推力。
	GetCharacterMovement()->bEnablePhysicsInteraction = false;
	bUseControllerRotationYaw = false;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AUWAnomalyAIController::StaticClass();
	Abilities = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	Abilities->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<UUWAnomalyAttributeSet>(TEXT("AnomalyAttributes"));
	AnomalyComponent = CreateDefaultSubobject<UUWAnomalyComponent>(TEXT("AnomalyComponent"));
}

// 近处和关键动作始终完整更新，远处离屏仅在蒙太奇播放时更新骨骼。
void AUWAnomalyCharacter::SetAnimationSignificance(float Significance)
{
	if (GetNetMode() == NM_DedicatedServer) return;

	auto* BudgetMesh = CastChecked<USkeletalMeshComponentBudgeted>(GetMesh());
	const bool bFullRate = Significance >= 1.f;
	BudgetMesh->VisibilityBasedAnimTickOption = bFullRate
		? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
		: EVisibilityBasedAnimTickOption::OnlyTickMontagesAndRefreshBonesWhenPlayingMontages;
	// 由可见性策略保证关键动作离屏更新，避免进入另有数量上限的离屏队列。
	BudgetMesh->SetComponentSignificance(Significance, bFullRate);
	// 升档时只唤醒被预算器暂停的网格，保留死亡等玩法主动禁用的状态。
	if (bFullRate && !BudgetMesh->PrimaryComponentTick.IsTickFunctionEnabled())
	{
		if (auto* Budget = IAnimationBudgetAllocator::Get(GetWorld()); Budget && Budget->IsComponentTickEnabled(BudgetMesh))
		{
			BudgetMesh->SetComponentTickEnabled(true);
		}
	}
}

// 返回当前怪异的能力系统组件。
UAbilitySystemComponent* AUWAnomalyCharacter::GetAbilitySystemComponent() const
{
	return Abilities;
}

// 等蓝图组件就绪后初始化怪异。
void AUWAnomalyCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (!IsValid(this) || IsActorBeingDestroyed()) return;

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (auto* Budget = IAnimationBudgetAllocator::Get(GetWorld()))
		{
			if (!Budget->GetEnabled()) Budget->SetEnabled(true);
			Budget->RegisterComponent(CastChecked<USkeletalMeshComponentBudgeted>(GetMesh()));
			SetAnimationSignificance(1.f);
		}
	}
	ConfigureAnomaly();
}

// 将怪异的有效配置交给共享组件初始化。
void AUWAnomalyCharacter::ConfigureAnomaly_Implementation()
{
	AnomalyComponent->InitializeAnomaly(AnomalyDefinition);
}

// 清理当前怪异的初始能力、效果和标签。
void AUWAnomalyCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	AnomalyComponent->ShutdownAnomaly();
	Super::EndPlay(Reason);
}
