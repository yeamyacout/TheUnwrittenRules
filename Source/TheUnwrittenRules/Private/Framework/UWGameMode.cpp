#include "Framework/UWGameMode.h"

#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Player/UWInvestigatorCharacter.h"
#include "TimerManager.h"

// 在带有指定标记的关卡位置生成食人路灯。
void AUWGameMode::StartPlay()
{
	// An unmarked level is unaffected. Resolve the content-defined class once, before pawn BeginPlay.
	if (FeedingLampClass && !FeedingLampMarker.IsNone())
	{
		for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(FeedingLampMarker))
			{
				FActorSpawnParameters Params;
				Params.OverrideLevel = It->GetLevel();
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				GetWorld()->SpawnActor<AUWAnomalyPawn>(FeedingLampClass, It->GetActorLocation(), It->GetActorRotation(), Params);
			}
		}
	}
	Super::StartPlay();
}

// 确认调查员死亡并安排下一名调查员重生。
bool AUWGameMode::ConsumeInvestigator(AUWInvestigatorCharacter* Investigator)
{
	if (!IsValid(Investigator) || !Investigator->GetActorEnableCollision())
	{
		return false;
	}
	auto* Player = Cast<APlayerController>(Investigator->GetController());
	if (!IsValid(Player) || Player->GetPawn() != Investigator || Investigator->IsConsumed())
	{
		return false;
	}

	Investigator->MarkConsumed();
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->StartCameraFade(0.f, 1.f, .2f, FLinearColor::Black, false, true);
	}
	// The lamp or its ability can disappear during the fade. The game mode owns the restart.
	FTimerHandle Timer;
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &ThisClass::RestartInvestigator,
		TWeakObjectPtr<APlayerController>(Player), TWeakObjectPtr<AUWInvestigatorCharacter>(Investigator), 3),
		FMath::Max(.3f, RestartDelay), false);
	return true;
}

// 清理上一名调查员并让玩家接管新角色。
void AUWGameMode::RestartInvestigator(TWeakObjectPtr<APlayerController> Player,
	TWeakObjectPtr<AUWInvestigatorCharacter> Previous, int32 AttemptsLeft)
{
	if (!Player.IsValid() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	if (Previous.IsValid() && Previous->IsConsumed())
	{
		if (Player->GetPawn() == Previous.Get())
		{
			Player->UnPossess();
		}
		if (!Previous->GetController())
		{
			Previous->Destroy();
		}
	}

	// Never replace a pawn already assigned by another system during the fade.
	if (!Player->GetPawn())
	{
		Player->FlushPressedKeys();
		RestartPlayer(Player.Get());
		if (!IsValid(Player->GetPawn()))
		{
			if (AttemptsLeft > 0)
			{
				FTimerHandle Retry;
				GetWorldTimerManager().SetTimer(Retry, FTimerDelegate::CreateUObject(this, &ThisClass::RestartInvestigator,
					Player, Previous, AttemptsLeft - 1), .25f, false);
				return;
			}
			UE_LOG(LogGameMode, Error, TEXT("No available start for the next investigator on %s"), *GetWorld()->GetName());
		}
		else if (Player->GetViewTarget() != Player->GetPawn())
		{
			Player->SetViewTarget(Player->GetPawn());
		}
	}
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->StartCameraFade(1.f, 0.f, .4f, FLinearColor::Black, false, false);
	}
}
