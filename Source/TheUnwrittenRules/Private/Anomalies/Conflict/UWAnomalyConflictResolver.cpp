#include "Anomalies/Conflict/UWAnomalyConflictResolver.h"

#include "Anomalies/Components/UWAnomalyComponent.h"
#include "Engine/World.h"
#include "Framework/UWGameMode.h"
#include "Player/UWInvestigatorCharacter.h"

// 排除自身、跨世界对象、无效目标和已经死亡的角色。
bool FUWAnomalyConflictResolver::IsValidTarget(const AActor* Attacker, const AActor* Target)
{
	if (!IsValid(Attacker) || !IsValid(Target) || Target == Attacker || Target->IsActorBeingDestroyed()
		|| Attacker->GetWorld() != Target->GetWorld())
	{
		return false;
	}
	if (const auto* Player = Cast<AUWInvestigatorCharacter>(Target))
	{
		return Player->IsPlayerControlled() && !Player->IsConsumed() && Player->GetActorEnableCollision();
	}
	const auto* Other = Target->FindComponentByClass<UUWAnomalyComponent>();
	return Other && Other->CanParticipateInConflict();
}

// 仅在同一权威世界处理专属弱点，复用死亡流程的免疫与防重入检查。
bool FUWAnomalyConflictResolver::ResolveWeakness(AActor* Victim, AActor* Cause)
{
	if (!IsValid(Victim) || !IsValid(Cause) || Victim->IsActorBeingDestroyed() || Cause->IsActorBeingDestroyed())
	{
		return false;
	}
	const UWorld* World = Victim->GetWorld();
	if (!World || World != Cause->GetWorld() || World->bIsTearingDown || World->IsNetMode(NM_Client))
	{
		return false;
	}
	auto* Anomaly = Victim->FindComponentByClass<UUWAnomalyComponent>();
	return IsValid(Anomaly) && Anomaly->Die(Cause);
}

// 先比较整批目标的当前等级，再统一执行死亡或反杀。
FUWAnomalyConflictOutcome FUWAnomalyConflictResolver::Resolve(AActor* Attacker, const TArray<AActor*>& Targets)
{
	FUWAnomalyConflictOutcome Outcome;
	if (!IsValid(Attacker) || !Attacker->HasAuthority() || Attacker->IsActorBeingDestroyed())
	{
		return Outcome;
	}
	auto* Source = Attacker->FindComponentByClass<UUWAnomalyComponent>();
	if (!Source || !Source->CanParticipateInConflict())
	{
		return Outcome;
	}

	const float Level = Source->GetAnomalyLevel();
	bool bBlocked = false;
	AActor* Counter = nullptr;
	float CounterLevel = Level;
	TArray<AActor*> Victims;
	for (AActor* Target : Targets)
	{
		if (!IsValidTarget(Attacker, Target))
		{
			continue;
		}
		Outcome.Result = EUWAnomalyConflictResult::CancelledOut;
		if (auto* Other = Target->FindComponentByClass<UUWAnomalyComponent>())
		{
			const float OtherLevel = Other->GetAnomalyLevel();
			if (OtherLevel > Level)
			{
				bBlocked = true;
				// 多个上位目标只反杀一次，同级反杀者按对象路径稳定选择。
				if (Other->bCounterKill && (!Counter || OtherLevel > CounterLevel
					|| (OtherLevel == CounterLevel && Target->GetPathName() < Counter->GetPathName())))
				{
					Counter = Target;
					CounterLevel = OtherLevel;
				}
			}
			if (OtherLevel >= Level || Other->bIndestructible)
			{
				continue;
			}
		}
		Victims.AddUnique(Target);
	}

	if (bBlocked)
	{
		if (Counter && Source->Die(Counter))
		{
			Outcome.Result = EUWAnomalyConflictResult::AttackerKilled;
		}
		return Outcome;
	}

	auto* Mode = Attacker->GetWorld()->GetAuthGameMode<AUWGameMode>();
	for (AActor* Victim : Victims)
	{
		if (!IsValidTarget(Attacker, Victim))
		{
			continue;
		}
		auto* Player = Cast<AUWInvestigatorCharacter>(Victim);
		const bool bKilled = Player ? Mode && Mode->ConsumeInvestigator(Player)
			: Victim->FindComponentByClass<UUWAnomalyComponent>()->Die(Attacker);
		if (bKilled)
		{
			Outcome.KilledTargets.Add(Victim);
			Outcome.Result = EUWAnomalyConflictResult::TargetsKilled;
		}
	}
	return Outcome;
}
