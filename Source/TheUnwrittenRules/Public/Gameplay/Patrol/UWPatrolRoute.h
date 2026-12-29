#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UWPatrolRoute.generated.h"

class USplineComponent;

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWPatrolRoute : public AActor
{
	GENERATED_BODY()

public:
	// 在编辑器中通过样条控制点编辑巡逻路线。
	AUWPatrolRoute();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Patrol")
	TObjectPtr<USplineComponent> Route;

	// 按控制点顺序返回世界坐标，闭合路线循环，开放路线折返。
	bool NextStop(int32& Cursor, FVector& Stop) const;
};
