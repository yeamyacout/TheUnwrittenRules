#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "UWBTTask_WaitForSignal.generated.h"

/** Sleeps without polling. A blackboard decorator aborts this branch when its input changes. */
UCLASS(meta=(DisplayName="Wait for Blackboard Change"))
class THEUNWRITTENRULES_API UUWBTTask_WaitForSignal : public UBTTaskNode
{
	GENERATED_BODY()

public:
	explicit UUWBTTask_WaitForSignal(const FObjectInitializer& Initializer) : Super(Initializer)
	{
		NodeName = TEXT("Wait for Blackboard Change");
	}

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override
	{
		return EBTNodeResult::InProgress;
	}
};
