#include "Anomalies/AI/UWAnomalyAIController.h"

// 启动当前怪异指定的行为树。
void AUWAnomalyAIController::StartAnomalyBehavior_Implementation(UBehaviorTree* BehaviorTree)
{
	RunBehaviorTree(BehaviorTree);
}
