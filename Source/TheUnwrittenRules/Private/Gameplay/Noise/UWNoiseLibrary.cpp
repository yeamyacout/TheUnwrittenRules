#include "Gameplay/Noise/UWNoiseLibrary.h"

#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Interaction/UWDoor.h"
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

// 只查询穿越的门洞，门自身发出的声音跳过自己的遮挡。
float UUWNoiseLibrary::DoorTransmission(const AActor* Source, const FVector& Location, const FVector& Listener)
{
	TArray<FHitResult> Crossings;
	Source->GetWorld()->LineTraceMultiByObjectType(Crossings, Location, Listener,
		FCollisionObjectQueryParams(DoorChannel), FCollisionQueryParams(SCENE_QUERY_STAT(DoorAudio), false, Source));
	float Gain = 1.f;
	for (const FHitResult& Hit : Crossings)
	{
		if (const auto* Door = Cast<AUWDoor>(Hit.GetActor()))
		{
			const FVector Normal = Door->GetActorRightVector();
			const FVector Center = Door->GetDoorwayCenter();
			if (FVector::DotProduct(Location - Center, Normal) * FVector::DotProduct(Listener - Center, Normal) < 0.)
			{
				Gain *= Door->Transmission();
			}
		}
	}
	return Gain;
}

// 单机游戏使用当前玩家视角作为短音效的接收位置。
float UUWNoiseLibrary::ListenerTransmission(const AActor* Source, const FVector& Location)
{
	const auto* PC = Source->GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController()) return 1.f;
	FVector Eye;
	FRotator Rotation;
	PC->GetPlayerViewPoint(Eye, Rotation);
	return DoorTransmission(Source, Location, Eye);
}
