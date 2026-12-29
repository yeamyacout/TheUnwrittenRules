#include "Anomalies/Data/UWAnomalyDefinition.h"

#include "BehaviorTree/BehaviorTree.h"
#include "GAS/Types/UWGrantedHandles.h"

// 检查等级、初始授予和可选的行为树。
void UUWAnomalyDefinition::ValidateSetup(FUWGrantValidation& Issues) const
{
	if (AnomalySetup.AnomalyLevel < 1)
	{
		Issues.Errors.Add(TEXT("AnomalyLevel must be at least 1."));
	}
	if (AnomalySetup.BehaviorTree && (!IsValid(AnomalySetup.BehaviorTree) || !AnomalySetup.BehaviorTree->RootNode))
	{
		Issues.Errors.Add(TEXT("BehaviorTree must have a root node."));
	}
	Issues.CheckRows(AnomalySetup.InitialAbilities, AnomalySetup.InitialEffects);
}

#if WITH_EDITOR
// 在编辑器验证数据资产时报告错误。
EDataValidationResult UUWAnomalyDefinition::IsDataValid(FDataValidationContext& Context) const
{
	FUWGrantValidation Issues;
	ValidateSetup(Issues);
	return Issues.Report(Context, Super::IsDataValid(Context));
}
#endif
