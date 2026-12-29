#pragma once

#include "CoreMinimal.h"
#include "UWAnomalyConflictTypes.generated.h"

/** 一次杀人规律对整批目标的结算结果。 */
UENUM(BlueprintType)
enum class EUWAnomalyConflictResult : uint8
{
	Invalid,
	TargetsKilled,
	AttackerKilled,
	CancelledOut
};

struct THEUNWRITTENRULES_API FUWAnomalyConflictOutcome
{
	EUWAnomalyConflictResult Result = EUWAnomalyConflictResult::Invalid;

	/** 只包含本次实际死亡的目标，不包含被反杀的攻击者。 */
	TArray<AActor*> KilledTargets;
};
