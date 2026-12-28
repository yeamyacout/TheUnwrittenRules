#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "UWFeedingLampAbility.generated.h"

class UUWFeedingLamp;

/** The executable graph lives in GA_FeedingLamp. One instance per lamp, one active cycle. */
UCLASS(Abstract, Blueprintable)
class THEUNWRITTENRULES_API UUWFeedingLampAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	// 配置吞噬能力的实例策略和防止重复激活的标签。
	UUWFeedingLampAbility();

	// 检查路灯是否常亮并满足能力激活条件。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.5", Units="s"))
	float WarningSeconds = 1.8f;

	/** Published to the blackboard for the behavior tree's recovery wait. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Lamp|Timing", meta=(ClampMin="0.1", Units="s"))
	float BlackoutSeconds = 2.4f;

	// 从能力当前作用的角色上查找路灯组件。
	UFUNCTION(BlueprintPure, Category="Lamp")
	UUWFeedingLamp* GetLamp() const;
};
