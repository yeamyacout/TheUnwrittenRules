#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UWPlayerController.generated.h"

class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;

/** Owns local input mappings across changes of investigator. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	// 为本地玩家安装探索操作的输入映射。
	virtual void SetupInputComponent() override;
	// 移除本控制器注册的探索输入映射。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	TObjectPtr<UInputMappingContext> ExplorationContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Investigator|Input")
	int32 ExplorationPriority = 0;

private:
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredInput;
};
