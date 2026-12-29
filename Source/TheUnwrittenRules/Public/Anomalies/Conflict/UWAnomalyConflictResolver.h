#pragma once

#include "CoreMinimal.h"
#include "Anomalies/Types/UWAnomalyConflictTypes.h"

/** 只在能力确认杀人规律成立后调用，无状态、无逐帧更新。 */
struct THEUNWRITTENRULES_API FUWAnomalyConflictResolver
{
	// 排除自身、跨世界对象、无效目标和已经死亡的角色。
	static bool IsValidTarget(const AActor* Attacker, const AActor* Target);

	// 先比较整批目标的当前等级，再统一执行死亡或反杀。
	static FUWAnomalyConflictOutcome Resolve(AActor* Attacker, const TArray<AActor*>& Targets);

	// 专属弱点已触发时跳过等级比较，允许怪异自我反噬。
	static bool ResolveWeakness(AActor* Victim, AActor* Cause);
};
