#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "UWPlayerController.generated.h"

class AUWInvestigatorCharacter;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UUWInteractionPrompt;
class UInputMappingContext;
struct FInputActionValue;
enum class EUWInteractionHint : uint8;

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

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> HoldDistanceAction;

	// 沿用蓝图已序列化的字段名和输入映射。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input", meta=(DisplayName="次要交互操作"))
	TSoftObjectPtr<UInputAction> KnockAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Interaction")
	TSubclassOf<UUWInteractionPrompt> InteractionPromptClass;

	// 根据当前映射生成简短的交互提示。
	void ShowInteractionPrompt(const FText& Action, EUWInteractionHint Hint, const FText& Secondary, bool bCanThrow);

protected:
	// 切换调查员时移除旧目标提示。
	virtual void SetPawn(APawn* InPawn) override;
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

	// 把滚轮输入传给当前持物组件。
	void HandleDistance(const FInputActionValue& Value);
	// 按下次要交互键时通知当前调查员。
	void HandleSecondaryInteraction();
	// 从运行中的增强输入映射读取当前操作键。
	FText KeyFor(const UInputAction* Action) const;
	// 通过能力输入标签查找当前操作键。
	FText KeyFor(FGameplayTag Tag) const;

	UPROPERTY(Transient)
	TObjectPtr<UUWInteractionPrompt> Prompt;

	TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredInput;
};
