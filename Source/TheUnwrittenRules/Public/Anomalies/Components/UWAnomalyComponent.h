#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "Anomalies/Types/UWAnomalySetup.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "UWAnomalyComponent.generated.h"

class UAbilitySystemComponent;
class UBehaviorTree;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUWAnomalyReady);

/** Owns the grants for a single pawn lifetime. Repossession restarts AI only. */
UCLASS(ClassGroup=(Anomaly))
class THEUNWRITTENRULES_API UUWAnomalyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 关闭共享组件的逐帧更新。
	UUWAnomalyComponent();

	// 设置等级和立场，授予能力、应用效果并启动行为树。
	/** Called from the base Blueprint. A second call on the same pawn is a no-op. */
	UFUNCTION(BlueprintCallable, Category="Anomaly")
	void InitializeAnomaly(const FUWAnomalySetup& Setup);

	// 解除控制器监听并回收本组件授予的能力、效果和标签。
	void ShutdownAnomaly();

	/** Bind during BeginPlay to observe initialized attributes, grants, effects and AI. */
	UPROPERTY(BlueprintAssignable, Category="Anomaly")
	FUWAnomalyReady OnAnomalyReady;

	// 判断怪异是否已完成初始化。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	bool IsAnomalyReady() const { return bReady; }

	// 读取效果生效后的怪异等级。
	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetAnomalyLevel() const;

private:
	// 刷新能力关联信息，等新控制器接管后再启动行为树。
	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);
	// 让当前 AI 控制器运行配置的行为树。
	void StartBehavior();

	UPROPERTY(Transient)
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(Transient)
	TObjectPtr<UBehaviorTree> BehaviorTree;

	TArray<FGameplayAbilitySpecHandle> Grants;
	TArray<FActiveGameplayEffectHandle> Effects;
	FGameplayTag Disposition;
	FTimerHandle PendingBehavior;
	bool bReady = false;
};
