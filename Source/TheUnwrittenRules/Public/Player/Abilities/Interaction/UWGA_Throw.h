#pragma once

#include "CoreMinimal.h"
#include "Player/Abilities/Base/UWInvestigatorAbility.h"
#include "UWGA_Throw.generated.h"

UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWGA_Throw : public UUWInvestigatorAbility
{
	GENERATED_BODY()

public:
	// 声明投掷能力的标签和互斥条件。
	UUWGA_Throw();

protected:
	// 提交能力并启动投掷。
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
