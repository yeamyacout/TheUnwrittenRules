#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UWPlayerController.generated.h"

class AUWInvestigatorCharacter;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/** Owns local input mappings across changes of investigator. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	// 从输入配置读取五个动作的默认引用，允许控制器蓝图覆盖。
	AUWPlayerController();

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TSoftObjectPtr<UInputAction> VaultAction;

private:
	// 只向当前接管的存活调查员发送操作，禁用输入时仍允许松键。
	AUWInvestigatorCharacter* GetInputInvestigator(bool bRelease = false) const;
	// 将移动轴传给调查员。
	void HandleMove(const FInputActionValue& Value);
	// 将视角轴传给调查员。
	void HandleLook(const FInputActionValue& Value);
	// 传递冲刺键的按下或松开状态。
	void HandleSprint(bool bHeld);
	// 传递蹲伏键的按下或松开状态。
	void HandleCrouch(bool bHeld);
	// 请求调查员尝试一次翻越。
	void HandleVault();

	TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredInput;
};
