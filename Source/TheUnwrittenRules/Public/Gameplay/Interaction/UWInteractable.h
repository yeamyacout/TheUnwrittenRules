#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "UWInteractable.generated.h"

enum class EUWInteractionHint : uint8
{
	Tap,
	Hold,
	Throw,
	Status
};

USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWInteractionOption
{
	GENERATED_BODY()

	/** 空提示表示当前无法交互。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="操作提示"))
	FText Prompt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="长按时长", ClampMin="0", Units="s"))
	float HoldSeconds = 0.f;

	/** 轻按在松键时完成，长按到阈值时启动持续操作，松键时结束。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="区分轻按与长按"))
	bool bTapOrHold = false;

	/** 状态提示可隐藏主键，仍允许目标处理尝试操作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="显示主交互按键"))
	bool bShowPrimaryKey = true;

	/** 留空时不显示或执行次要操作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="次要操作提示"))
	FText SecondaryPrompt;
};

UINTERFACE(Blueprintable)
class THEUNWRITTENRULES_API UUWInteractable : public UInterface
{
	GENERATED_BODY()
};

/** 由场景物体提供交互行为，调查员只负责发起和结束。 */
class THEUNWRITTENRULES_API IUWInteractable
{
	GENERATED_BODY()

public:
	// 查询当前可用操作，不改变物体状态。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	FUWInteractionOption QueryInteraction(APawn* User) const;

	// 执行目标提供的次要操作，返回是否成功。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	bool SecondaryInteraction(APawn* User);

	// 接受交互请求，返回 false 时不进入交互状态。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	bool BeginInteraction(APawn* User);

	// 将长按进度通知给当前物体。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void UpdateInteraction(APawn* User, float Progress);

	// 完成普通操作、长按或正常放下。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void CompleteInteraction(APawn* User);

	// 收回未完成的操作，供死亡、超距等中断使用。
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void CancelInteraction(APawn* User);
};
