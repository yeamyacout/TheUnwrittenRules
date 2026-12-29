#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorMovementAbility.h"
#include "UWGA_Vault.generated.h"

UCLASS()
class THEUNWRITTENRULES_API UUWGA_Vault : public UUWInvestigatorMovementAbility
{
	GENERATED_BODY()

public:
	// 配置翻越能力标签和阻断条件。
	UUWGA_Vault();

protected:
	// 请求开始翻越。
	virtual bool StartAction_Implementation(AUWInvestigatorCharacter* Player) override;
	// 解除完成回调并中断仍在执行的翻越。
	virtual void StopAction_Implementation(AUWInvestigatorCharacter* Player) override;

private:
	// 根据翻越组件返回的实际结果结束或取消能力。
	void OnVaultEnded(bool bInterrupted);
};
