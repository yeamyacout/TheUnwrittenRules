#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Anomalies/Components/UWAnomalyComponent.h"
#include "GameFramework/Pawn.h"
#include "UWAnomalyPawn.generated.h"

class UUWAnomalyAttributeSet;

/** Fixed anomaly with a scene root for the Blueprint's own geometry and sensors. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWAnomalyPawn : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AUWAnomalyPawn();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Anomaly", meta=(ShowOnlyInnerProperties))
	FUWAnomalySetup AnomalySetup;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyComponent> AnomalyComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Anomaly|Components")
	TObjectPtr<UUWAnomalyAttributeSet> Attributes;

protected:
	/** Called after all Blueprint components have begun play, even if a child overrides BeginPlay. */
	UFUNCTION(BlueprintNativeEvent, Category="Anomaly")
	void ConfigureAnomaly();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};
