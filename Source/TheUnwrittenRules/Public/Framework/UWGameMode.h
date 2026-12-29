#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "UWGameMode.generated.h"

class AUWInvestigatorCharacter;

// 配置调查员和玩家控制器，处理死亡与重生。
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API AUWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	// 确认调查员死亡并安排下一名调查员重生。
	// A lethal rule is final. Retain the controller and its local input mapping across the handoff.
	bool ConsumeInvestigator(AUWInvestigatorCharacter* Investigator);

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Town|Investigator", meta=(ClampMin="0.3", Units="s"))
	float RestartDelay = 1.1f;

private:
	// 清理上一名调查员并让玩家接管新角色。
	void RestartInvestigator(TWeakObjectPtr<APlayerController> Player,
		TWeakObjectPtr<AUWInvestigatorCharacter> Previous, int32 AttemptsLeft);
};
