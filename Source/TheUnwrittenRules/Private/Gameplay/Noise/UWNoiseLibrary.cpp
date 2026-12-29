#include "Gameplay/Noise/UWNoiseLibrary.h"

#include "GameFramework/Actor.h"
#include "Perception/AISense_Hearing.h"

// 独立于实际播放和玩家音量，在权威端按原始强度和传播半径上报。
void UUWNoiseLibrary::ReportGameplayNoise(AActor* Source, FVector Location, FGameplayTag NoiseTag,
	float Loudness, float MaxRange)
{
	if (!IsValid(Source) || !Source->HasAuthority() || Source->IsActorBeingDestroyed() || !NoiseTag.IsValid()
		|| Location.ContainsNaN() || !FMath::IsFinite(Loudness) || !FMath::IsFinite(MaxRange)
		|| Loudness <= 0.f || MaxRange <= 0.f)
	{
		return;
	}

	// UE 5.8 在 Hearing 中会把事件半径乘以响度，预先抵消这一步，保留独立的 AI 听力上限。
	UAISense_Hearing::ReportNoiseEvent(Source, Location, Loudness, Source, MaxRange / Loudness, NoiseTag.GetTagName());
}
