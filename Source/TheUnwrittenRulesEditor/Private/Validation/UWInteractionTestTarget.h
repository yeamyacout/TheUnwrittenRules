#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "GameFramework/Actor.h"
#include "UWInteractionTestTarget.generated.h"

UCLASS(NotBlueprintable, HideDropdown, Transient)
class AUWInteractionTestTarget : public AActor, public IUWInteractable
{
	GENERATED_BODY()

public:
	// 用纯交互对象验证接口可独立于物理抓取运行。
	AUWInteractionTestTarget()
	{
		auto* Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(8));
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		SetRootComponent(Shape);
	}

	// 为测试提供可切换的瞬时和持续操作。
	virtual FUWInteractionOption QueryInteraction_Implementation(APawn* User) const override
	{
		FUWInteractionOption Option;
		Option.Prompt = FText::FromString(TEXT("检查"));
		Option.HoldSeconds = Duration;
		if (bOfferSecondary) Option.SecondaryPrompt = FText::FromString(TEXT("查看背面"));
		return Option;
	}

	// 验证非门物体也能独立响应次要交互。
	virtual bool SecondaryInteraction_Implementation(APawn* User) override { ++SecondaryCount; return true; }
	// 记录收到的有效请求。
	virtual bool BeginInteraction_Implementation(APawn* User) override { ++Starts; return true; }
	// 记录实际长按进度。
	virtual void UpdateInteraction_Implementation(APawn* User, float Value) override { Progress = Value; }
	// 记录完成事件次数。
	virtual void CompleteInteraction_Implementation(APawn* User) override { ++Completed; }
	// 记录取消事件次数。
	virtual void CancelInteraction_Implementation(APawn* User) override { ++Cancelled; }

	float Duration = 0.f;
	float Progress = 0.f;
	bool bOfferSecondary = false;
	int32 SecondaryCount = 0;
	int32 Starts = 0;
	int32 Completed = 0;
	int32 Cancelled = 0;
};
