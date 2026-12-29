#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UWWatchmanEchoZone.generated.h"

class UBoxComponent;

/** 有明确混响的拱廊、隧道或钟楼内室。 */
UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWWatchmanEchoZone : public AActor
{
	GENERATED_BODY()

public:
	// 设置只与角色重叠的回声区域，运行时不显示边框。
	AUWWatchmanEchoZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Echo")
	TObjectPtr<UBoxComponent> Bounds;
};
