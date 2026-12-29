#pragma once

#include "CoreMinimal.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "UWWatchmanAIController.generated.h"

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWWatchmanAIController : public AUWAnomalyAIController
{
	GENERATED_BODY()

public:
	// 仅创建听觉感知器，不注册视觉。
	AUWWatchmanAIController();

	// 将门轴、墙角及巡逻点投到同层的邻近可走区域，保留黑板的原始坐标。
	virtual FPathFollowingRequestResult MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath = nullptr) override;

protected:
	// 依据本次接管角色的数据配置感知上限。
	virtual void OnPossess(APawn* InPawn) override;
	// 切换角色前清空旧声源和感知回调。
	virtual void OnUnPossess() override;

private:
	// 等当前怪异的配置就绪后启用听觉，并刷新有效距离。
	UFUNCTION()
	void ConfigureHearing();

	// 只转发新收到的听觉刺激，忽略遗忘通知。
	UFUNCTION()
	void Heard(AActor* Source, FAIStimulus Stimulus);
};
