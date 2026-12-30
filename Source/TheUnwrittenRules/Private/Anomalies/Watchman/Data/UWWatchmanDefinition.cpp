#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"

#include "Abilities/GameplayAbility.h"
#include "Algo/Count.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Watchman/Animation/UWWatchmanAnimation.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "Gameplay/Combat/UWAnimNotifyState_MeleeTrace.h"
#include "GameplayTags/UWGameplayTags.h"

// 检查行动参数范围以及警告、处决能力的授予配置。
void UUWWatchmanDefinition::ValidateSetup(FUWGrantValidation& Issues) const
{
	Super::ValidateSetup(Issues);
	if (!AnomalySetup.BehaviorTree)
	{
		Issues.Errors.Add(TEXT("The watchman requires a behavior tree."));
	}
	if (!WarningMontage || !FMath::IsFinite(WarningMontage->RateScale) || WarningMontage->RateScale <= 0.f
		|| Algo::CountIf(WarningMontage->Notifies, [](const FAnimNotifyEvent& Event)
		{ return IsValid(Event.Notify) && Event.Notify->IsA<UUWAnimNotify_WatchmanBaton>(); }) != 1)
	{
		Issues.Errors.Add(TEXT("Warning needs a positive-rate montage with one Watchman Baton Impact notify."));
	}
	if (!ExecutionMontage || !FMath::IsFinite(ExecutionMontage->RateScale) || ExecutionMontage->RateScale <= 0.f
		|| Algo::CountIf(ExecutionMontage->Notifies, [](const FAnimNotifyEvent& Event)
		{ return IsValid(Event.NotifyStateClass) && Event.NotifyStateClass->IsA<UUWAnimNotifyState_MeleeTrace>() && Event.GetDuration() > 0.f; }) != 1)
	{
		Issues.Errors.Add(TEXT("Execution needs a positive-rate montage with one melee trace window."));
	}
	if (!KnockSound || !EchoSound || !SwingSound || !RattleSound || !Attenuation)
	{
		Issues.Errors.Add(TEXT("Watchman audio requires the four baton sounds and a distance attenuation asset."));
	}
	if ((!WalkFootsteps.IsEmpty() || !RunFootsteps.IsEmpty()) && !FootstepAttenuation)
	{
		Issues.Errors.Add(TEXT("Watchman footsteps need a spatial attenuation asset."));
	}
	if (!FMath::IsFinite(WalkHearingRadius) || WalkHearingRadius < 0.f)
	{
		Issues.Errors.Add(TEXT("Walk hearing radius must be finite and non-negative."));
	}
	for (const float Value : { HearingRadius, ListeningRadius, NoiseThreshold, MergeInterval, WarningGrace,
		WarningWindow, LoseTrailAfter, BreathRadius, InvestigationBreathRadius, PatrolSpeed, AlertSpeed, HuntSpeed, ListenMin, ListenMax,
		SwingRadius, EchoDelay, WakeThreshold, WakeRadius, RevivalDelay, BatonLoudness, BatonRange })
	{
		if (!FMath::IsFinite(Value) || Value <= 0.f)
		{
			Issues.Errors.Add(TEXT("Watchman distances, thresholds, speeds and durations must be positive and finite."));
			break;
		}
	}
	if (ListeningRadius < HearingRadius || ListenMax < ListenMin || WarningWindow <= FMath::Max(WarningGrace, MergeInterval)
		|| BreathRadius < SwingRadius)
	{
		Issues.Errors.Add(TEXT("Check hearing, listening, grace, execution ranges."));
	}
	for (const FGameplayTag& Tag : { UWGameplayTags::Ability::Anomaly::Watchman::Warn.GetTag(),
		UWGameplayTags::Ability::Anomaly::Watchman::Execute.GetTag() })
	{
		int32 Matches = 0;
		for (const auto& Row : AnomalySetup.InitialAbilities)
		{
			if (Row.Ability && Row.Ability.GetDefaultObject()->GetAssetTags().HasTagExact(Tag))
			{
				++Matches;
				if (Row.bActivateOnSpawn)
				{
					Issues.Errors.Add(Tag.ToString() + TEXT(" must be started by the behavior tree."));
				}
			}
		}
		if (Matches != 1)
		{
			Issues.Errors.Add(TEXT("Expected one ability with tag ") + Tag.ToString());
		}
	}
}
