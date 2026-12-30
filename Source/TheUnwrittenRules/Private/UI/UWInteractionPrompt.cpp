#include "UI/UWInteractionPrompt.h"

#include "Components/TextBlock.h"

// 提示不拦截鼠标事件，不抢占游戏输入。
void UUWInteractionPrompt::SetPrompt(const FText& Text)
{
	PromptText->SetText(Text);
	SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}
