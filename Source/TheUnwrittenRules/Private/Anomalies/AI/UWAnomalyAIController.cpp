#include "Anomalies/AI/UWAnomalyAIController.h"

#include "Anomalies/Base/UWAnomalyPawn.h"

// 只停用固定型怪异控制器的朝向更新，不影响行为树和感知组件。
void AUWAnomalyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (GetPawn() == InPawn && InPawn && !GetClass()->IsFunctionImplementedInScript(TEXT("ReceiveTick")))
	{
		SetActorTickEnabled(!InPawn->IsA<AUWAnomalyPawn>());
	}
}

// 启动当前怪异指定的行为树。
void AUWAnomalyAIController::StartAnomalyBehavior_Implementation(UBehaviorTree* BehaviorTree)
{
	RunBehaviorTree(BehaviorTree);
}
