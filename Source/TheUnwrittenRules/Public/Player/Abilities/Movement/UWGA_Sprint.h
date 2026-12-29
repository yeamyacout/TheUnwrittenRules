#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorMovementAbility.h"
#include "UWGA_Sprint.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWGA_Sprint : public UUWInvestigatorMovementAbility
{
	GENERATED_BODY()

public:
	// 配置冲刺能力标签和阻断条件。
	UUWGA_Sprint();

protected:
	// 请求开始冲刺。
	virtual bool StartAction_Implementation(AUWInvestigatorCharacter* Player) override;
	// 恢复步行速度。
	virtual void StopAction_Implementation(AUWInvestigatorCharacter* Player) override;
};
