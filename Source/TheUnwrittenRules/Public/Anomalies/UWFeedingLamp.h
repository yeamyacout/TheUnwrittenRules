#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UWFeedingLamp.generated.h"

class AUWInvestigatorCharacter;
class UAudioComponent;
class UBlackboardComponent;
class UBoxComponent;
class UPointLightComponent;
class USpotLightComponent;
class USoundBase;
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

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FUWLampReading, UBlackboardComponent*, Board,
	AUWInvestigatorCharacter*, Investigator, EUWLampPhase, CurrentPhase, float, BlackoutSeconds);

/** Lamp-only perception and presentation. BP_FeedingLamp owns the geometry and all GAS configuration. */
UCLASS(ClassGroup=(Anomaly), meta=(BlueprintSpawnableComponent, DisplayName="Feeding Lamp"))
class THEUNWRITTENRULES_API UUWFeedingLamp : public UActorComponent
{
	GENERATED_BODY()

public:
	UUWFeedingLamp();
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	/** Connect the lamp's actual Blueprint components from the construction script. */
	UFUNCTION(BlueprintCallable, Category="Lamp|Presentation")
	void ConfigureFixture(UStaticMeshComponent* LampMesh, UBoxComponent* Sensor,
		USpotLightComponent* LightPool, UPointLightComponent* Glow, UAudioComponent* Audio);

	UPROPERTY(BlueprintAssignable, Category="Lamp|Perception")
	FUWLampReading OnReadingChanged;

	/** Resolve the lamp action from the owner's GAS grants, independent of list position. */
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	TSubclassOf<UUWFeedingLampAbility> GetFeedingAbility() const;

	/** Typed lookup for the behavior tree and the ability graph. */
	UFUNCTION(BlueprintPure, Category="Lamp|Rule")
	static UUWFeedingLamp* FindLamp(const AActor* Actor);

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

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UStaticMeshComponent> Fixture;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UPointLightComponent> Halo;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
	TObjectPtr<UAudioComponent> Filament;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> WarningSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Presentation")
	TObjectPtr<USoundBase> CutoutSound;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Lamp|Components")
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

	UFUNCTION()
	void ControllerChanged(APawn* Pawn, AController* Previous, AController* Current);

	bool HasFixture() const;
	void SetOutput(const FLinearColor& Tint, float Strength);
	void PublishReading(AUWInvestigatorCharacter* Investigator);
	void RefreshReading();
	void PlayCue(USoundBase* Sound, float Duration = 0.f);
	bool CollectOccupants(TArray<AUWInvestigatorCharacter*>& Out) const;

	TWeakObjectPtr<UBlackboardComponent> LastBoard;
	TWeakObjectPtr<AUWInvestigatorCharacter> LastInvestigator;
	EUWLampPhase LastPhase = EUWLampPhase::Lit;
	double WarningStart = 0.0;
	float WarningDuration = 0.f;
	bool bEndingPlay = false;
};
