#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "UWAnomalyComponent.generated.h"

class UAbilitySystemComponent;
class UBehaviorTree;
class UGameplayAbility;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAnomalyAbility
{
	GENERATED_BODY()

	/** Any Gameplay Ability class. A repeated class is granted only once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability")
	TSubclassOf<UGameplayAbility> Ability;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability", meta=(ClampMin="1"))
	int32 Level = 1;

	/** Try once after all grants and initial effects. Leave off for tree-driven actions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ability")
	bool bActivateOnSpawn = false;
};

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAnomalyEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> Effect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effect", meta=(ClampMin="1"))
	float Level = 1.f;
};

/** The same authoring fields are exposed on the Class Defaults of both pawn families. */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAnomalySetup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly")
	FName AnomalyId;

	/** Starting value of the GAS Anomaly Level attribute, independent of ability levels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(ClampMin="1"))
	int32 AnomalyLevel = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(Categories="Anomaly.Disposition"))
	FGameplayTag Disposition;

	/** Grant at spawn. Removing a row removes that grant on the next spawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(TitleProperty="Ability"))
	TArray<FUWAnomalyAbility> InitialAbilities;

	/** Apply to self, in order, before activating any startup abilities. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly", meta=(TitleProperty="Effect"))
	TArray<FUWAnomalyEffect> InitialEffects;

	/** Optional. The AI controller initializes the tree's own blackboard. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anomaly")
	TObjectPtr<UBehaviorTree> BehaviorTree;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUWAnomalyReady);

/** Owns the grants for a single pawn lifetime. Repossession restarts AI only. */
UCLASS(ClassGroup=(Anomaly))
class THEUNWRITTENRULES_API UUWAnomalyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UUWAnomalyComponent();

	/** Called from the base Blueprint. A second call on the same pawn is a no-op. */
	UFUNCTION(BlueprintCallable, Category="Anomaly")
	void InitializeAnomaly(const FUWAnomalySetup& Setup);

	void ShutdownAnomaly();

	/** Bind during BeginPlay to observe initialized attributes, grants, effects and AI. */
	UPROPERTY(BlueprintAssignable, Category="Anomaly")
	FUWAnomalyReady OnAnomalyReady;

	UFUNCTION(BlueprintPure, Category="Anomaly")
	bool IsAnomalyReady() const { return bReady; }

	UFUNCTION(BlueprintPure, Category="Anomaly")
	float GetAnomalyLevel() const;

private:
	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);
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
