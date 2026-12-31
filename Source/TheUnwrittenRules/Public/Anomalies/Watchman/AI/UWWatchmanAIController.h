#pragma once

#include "CoreMinimal.h"
#include "Anomalies/AI/UWAnomalyAIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "UWWatchmanAIController.generated.h"

class AUWDoor;
struct FUWWatchmanDetour;

UCLASS(Blueprintable)
class THEUNWRITTENRULES_API AUWWatchmanAIController : public AUWAnomalyAIController
{
	GENERATED_BODY()

public:
	// 仅创建听觉感知器，不注册视觉。
	AUWWatchmanAIController();

	// 将门轴、墙角及巡逻点投到同层的邻近可走区域，保留黑板的原始坐标。
	virtual FPathFollowingRequestResult MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath = nullptr) override;

	// 由行为树刷新服务检查正在执行的移动请求与门扇的关系。
	void UpdateDoorPassage();

protected:
	// 依据本次接管角色的数据配置感知上限。
	virtual void OnPossess(APawn* InPawn) override;
	// 切换角色前清空旧声源和感知回调。
	virtual void OnUnPossess() override;

	// 当前移动被替换或终止后取消未完成的绕路。
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

private:
	// 尝试占用本世界的一个绕路名额，满载时留给下一次服务刷新。
	void BeginDetour(AUWDoor& Door);
	// 同一时间仅提交一段完整路径，按门洞两侧从近到远试探。
	void QueryDetourLeg();
	// 在游戏线程复核移动请求和门状态，接收有效路段。
	void OnDetourLeg(uint32 QueryID, ENavigationQueryResult::Type Result, FNavPathSharedPtr Leg);
	// 清理旧请求，已在执行的异步查询由回调按编号丢弃。
	void ClearDoorWait();
	// 恢复原移动请求，或将确实无路的结果交还行为树。
	void FinishDoorWait(bool bBlocked);

	TSharedPtr<FUWWatchmanDetour> Detour;
	TSharedPtr<FUWWatchmanDetour> LastFailure;

	TWeakObjectPtr<AUWDoor> WaitingDoor;
	FAIRequestID DoorRequest;
	double DoorDeadline = 0.;

	// 等当前怪异的配置就绪后启用听觉，并刷新有效距离。
	UFUNCTION()
	void ConfigureHearing();

	// 只转发新收到的听觉刺激，忽略遗忘通知。
	UFUNCTION()
	void Heard(AActor* Source, FAIStimulus Stimulus);
};
