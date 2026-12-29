#include "Anomalies/Watchman/Data/UWWatchmanDefinition.h"

#include "Abilities/GameplayAbility.h"
#include "Algo/Count.h"
#include "Animation/AnimMontage.h"
#include "Anomalies/Watchman/Animation/UWWatchmanAnimation.h"
#include "GAS/Types/UWGrantedHandles.h"
#include "GameplayTags/UWGameplayTags.h"

// 检查行动参数范围以及警告、处决能力的授予配置。
void UUWWatchmanDefinition::ValidateSetup(FUWGrantValidation& Issues) const
{
	Super::ValidateSetup(Issues);
	if (!AnomalySetup.BehaviorTree)
	{
		Issues.Errors.Add(TEXT("The watchman requires a behavior tree."));
	}
	for (const UAnimMontage* Montage : { WarningMontage.Get(), ExecutionMontage.Get() })
	{
		if (!Montage || !FMath::IsFinite(Montage->RateScale) || Montage->RateScale <= 0.f
			|| Algo::CountIf(Montage->Notifies, [](const FAnimNotifyEvent& Event)
			{ return IsValid(Event.Notify) && Event.Notify->IsA<UUWAnimNotify_WatchmanBaton>(); }) != 1)
		{
			Issues.Errors.Add(TEXT("Warning and execution each need a positive-rate montage with exactly one Watchman Baton Impact notify."));
			break;
		}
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
		WarningWindow, LoseTrailAfter, BreathRadius, PatrolSpeed, AlertSpeed, HuntSpeed, ListenMin, ListenMax,
		SwingRadius, ExecuteRadius, EchoDelay, WakeThreshold, WakeRadius, RevivalDelay, BatonLoudness, BatonRange })
	{
		if (!FMath::IsFinite(Value) || Value <= 0.f)
		{
			Issues.Errors.Add(TEXT("Watchman distances, thresholds, speeds and durations must be positive and finite."));
			break;
		}
	}
	if (ListeningRadius < HearingRadius || ListenMax < ListenMin || WarningWindow <= FMath::Max(WarningGrace, MergeInterval)
		|| BreathRadius < ExecuteRadius || ExecuteRadius < SwingRadius)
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
