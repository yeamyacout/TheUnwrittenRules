#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Gameplay/Interaction/UWInteractable.h"
#include "UWDoorBoltComponent.generated.h"

// 独立接收准星命中，沿用调查员的普通轻按交互。
UCLASS(meta=(DisplayName="内侧门栓交互"))
class THEUNWRITTENRULES_API UUWDoorBoltComponent : public UBoxComponent, public IUWInteractable
{
	GENERATED_BODY()

public:
	// 只参与视线查询，不阻挡角色和投掷物。
	UUWDoorBoltComponent();
	// 按门锁状态给出当前可用的提示。
	virtual FUWInteractionOption QueryInteraction_Implementation(APawn* User) const override;
	// 校验当前操作侧和门板状态。
	virtual bool BeginInteraction_Implementation(APawn* User) override;
	// 完成一次拨动，不转发给门板的开合操作。
	virtual void CompleteInteraction_Implementation(APawn* User) override;
};
