#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorMovementAbility.h"
#include "UWGA_Crouch.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWGA_Crouch : public UUWInvestigatorMovementAbility
{
	GENERATED_BODY()

public:
	// 配置蹲伏能力标签和阻断条件。
	UUWGA_Crouch();

protected:
	// 请求开始蹲伏。
	virtual bool StartAction_Implementation(AUWInvestigatorCharacter* Player) override;
	// 请求起身，保留移动组件的头顶净空检查。
	virtual void StopAction_Implementation(AUWInvestigatorCharacter* Player) override;
};
