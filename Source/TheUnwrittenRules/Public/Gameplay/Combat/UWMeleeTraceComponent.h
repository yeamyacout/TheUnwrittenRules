#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "UWMeleeTraceComponent.generated.h"

/** 在动画指定的攻击区间内扫掠武器插槽，将实际接触的角色交给 GAS。 */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent, DisplayName="近战轨迹检测"))
class THEUNWRITTENRULES_API UUWMeleeTraceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 留空时直接采样播放动画的骨骼网格，可用于爪击。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="近战检测", meta=(DisplayName="武器组件标签"))
	FName WeaponComponentTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="近战检测", meta=(DisplayName="轨迹采样插槽"))
	TArray<FName> TraceSockets;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="近战检测", meta=(DisplayName="扫掠半径", ClampMin="0.1", Units="cm"))
	float TraceRadius = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="近战检测", meta=(DisplayName="命中事件", Categories="Event"))
	FGameplayTag HitEventTag;

	// 定位本次攻击的武器，记录各插槽的起始位置。
	void BeginTrace(USkeletalMeshComponent* Mesh);
	// 在相邻姿势之间扫掠，按本次攻击去重并投递命中事件。
	void TraceFrame(USkeletalMeshComponent* Mesh);
	// 结束攻击区间，清除这次攻击的采样和命中记录。
	void EndTrace();

private:
	// 从当前骨骼姿势计算武器变换，避免手持组件滞后一帧。
	FTransform WeaponTransform(const USkeletalMeshComponent* Mesh) const;

	TWeakObjectPtr<UMeshComponent> Weapon;
	TArray<FVector> PreviousPositions;
	TSet<TWeakObjectPtr<AActor>> HitActors;
};
