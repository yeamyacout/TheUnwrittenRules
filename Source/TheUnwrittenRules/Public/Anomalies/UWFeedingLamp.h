#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameFramework/Pawn.h"
#include "UWFeedingLamp.generated.h"

class AUWInvestigatorCharacter;
class UAudioComponent;
class UBlackboardComponent;
class UBoxComponent;
class UCapsuleComponent;
class UPointLightComponent;
class USpotLightComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UUWFeedingLampAbility;

UENUM(BlueprintType)
enum class EUWLampPhase : uint8
{
	Lit,
	Warning,
	Blackout
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUWLampPhaseChanged, EUWLampPhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FUWLampConsumed, AUWInvestigatorCharacter*, Investigator);

/** Origin is the centre of the pool at paving height. The post is off the player's path. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWFeedingLamp : public APawn, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AUWFeedingLamp();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;

	/** BP_FeedingLamp publishes a changed reading to its own controller. */
	UFUNCTION(BlueprintImplementableEvent, Category="Lamp|Perception")
	void UpdateLampBlackboard(UBlackboardComponent* Board, AUWInvestigatorCharacter* Investigator,
		EUWLampPhase CurrentPhase, float BlackoutSeconds);

	/** The tree may run one frame after a blackboard notification. */
	UFUNCTION(BlueprintPure, Category="Lamp|Perception")
	bool HasInvestigatorInLight() const;

	/** Take a new sample at the deadline. Never use the blackboard's last target as a victim. */
	UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="Lamp|Rule")
	TArray<AUWInvestigatorCharacter*> SnapshotLightPool() const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	int32 StartWarning(float Seconds);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	bool CutPower(int32 ExpectedCycle);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Rule")
	void ConsumeInvestigator(AUWInvestigatorCharacter* Investigator, int32 ExpectedCycle);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lamp|Presentation")
	void Relight();

	// Camera motion, mesh offsets and capsule radius never affect the rule.
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	bool IsInLightPool(FVector Location) const;

	UPROPERTY(BlueprintAssignable, Category="Lamp|Events")
	FUWLampPhaseChanged OnPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category="Lamp|Events")
	FUWLampConsumed OnInvestigatorConsumed;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Lamp|Rule")
	EUWLampPhase Phase = EUWLampPhase::Lit;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Lamp|Rule")
	int32 CycleNumber = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lamp|Rule", meta=(ClampMin="100", ClampMax="400", Units="cm"))
	float Radius = 300.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Rule")
	TSubclassOf<UUWFeedingLampAbility> FeedingAbility;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UAbilitySystemComponent> Abilities;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UStaticMeshComponent> Fixture;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UPointLightComponent> Halo;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UAudioComponent> Filament;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<UStaticMesh> FixtureMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> WarningSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> CutoutSound;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UCapsuleComponent> Post;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UBoxComponent> Proximity;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation", meta=(ClampMin="0"))
	float BeamCandelas = 2050.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	FLinearColor LitTint = FLinearColor(1.f, .50f, .125f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	FLinearColor WarningTint = FLinearColor(1.f, .083f, .019f);

	// A faint reflection remains visible on stone when the player walks beneath the lantern.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation", meta=(ClampMin="0"))
	float WarningSpillCandelas = 540.f;

private:
	UFUNCTION()
	void WakeForPawn(AActor* Overlapped, AActor* Other);

	void ConfigureFixture();
	void SetOutput(const FLinearColor& Tint, float Strength);
	void PublishReading(AUWInvestigatorCharacter* Investigator);
	void RefreshReading();
	void PlayCue(USoundBase* Sound, float Duration = 0.f);
	bool CollectOccupants(TArray<AUWInvestigatorCharacter*>& Out) const;

	FGameplayAbilitySpecHandle CycleHandle;
	TWeakObjectPtr<UBlackboardComponent> LastBoard;
	TWeakObjectPtr<AUWInvestigatorCharacter> LastInvestigator;
	EUWLampPhase LastPhase = EUWLampPhase::Lit;
	double WarningStart = 0.0;
	float WarningDuration = 0.f;
	bool bEndingPlay = false;
};
