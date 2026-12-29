#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "UWPlayerController.generated.h"

class AUWInvestigatorCharacter;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/** 控制器负责把按键翻译成输入标签，具体能力由调查员数据资产决定。 */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWAbilityInputBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input")
	TSoftObjectPtr<UInputAction> Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input", meta=(Categories="Input"))
	FGameplayTag InputTag;
};

/** Owns local input mappings across changes of investigator. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	// 注册探索映射并绑定控制器的增强输入事件。
	virtual void SetupInputComponent() override;
	// 移除本控制器注册的探索输入映射。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TObjectPtr<UInputMappingContext> ExplorationContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	int32 ExplorationPriority = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input", meta=(TitleProperty="InputTag"))
	TArray<FUWAbilityInputBinding> AbilityInputs;

private:
	// 只向当前接管的存活调查员发送操作，禁用输入时仍允许松键。
	AUWInvestigatorCharacter* GetInputInvestigator(bool bRelease = false) const;
	// 将移动轴传给调查员。
	void HandleMove(const FInputActionValue& Value);
	// 将视角轴传给调查员。
	void HandleLook(const FInputActionValue& Value);
	// 将当前输入标签和按键状态发送给正在控制的调查员。
	void HandleAbilityInput(FGameplayTag InputTag, bool bPressed);

	TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredInput;
};
