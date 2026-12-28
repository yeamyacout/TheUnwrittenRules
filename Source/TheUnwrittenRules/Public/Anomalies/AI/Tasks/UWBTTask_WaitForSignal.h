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
	// 设置等待黑板变化任务的显示名称。
	explicit UUWBTTask_WaitForSignal(const FObjectInitializer& Initializer) : Super(Initializer)
	{
		NodeName = TEXT("Wait for Blackboard Change");
	}

	// 保持任务运行，等待行为树在黑板变化时中断。
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override
	{
		return EBTNodeResult::InProgress;
	}
};
