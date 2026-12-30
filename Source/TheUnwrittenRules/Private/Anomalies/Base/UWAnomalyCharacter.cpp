#include "Anomalies/Base/UWAnomalyCharacter.h"

#include "AbilitySystemComponent.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Anomalies/Attributes/UWAnomalyAttributeSet.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

// 配置移动型怪异的转向、AI 和能力组件。
AUWAnomalyCharacter::AUWAnomalyCharacter()
{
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

// 返回当前怪异的能力系统组件。
UAbilitySystemComponent* AUWAnomalyCharacter::GetAbilitySystemComponent() const
{
	return Abilities;
}

// 等蓝图组件就绪后初始化怪异。
void AUWAnomalyCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(this) && !IsActorBeingDestroyed())
	{
		ConfigureAnomaly();
	}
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
