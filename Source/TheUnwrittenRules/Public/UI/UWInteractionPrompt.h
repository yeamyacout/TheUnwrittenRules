#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UWInteractionPrompt.generated.h"

class UTextBlock;

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWInteractionPrompt : public UUserWidget
{
	GENERATED_BODY()

public:
	// 只在提示变化时刷新文本，并在没有目标时隐藏。
	void SetPrompt(const FText& Text);

private:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> PromptText;
};
