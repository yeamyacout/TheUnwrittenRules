#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "UWImportGaspCommandlet.generated.h"

/** Builds local-only Manny locomotion, Pose Search databases and Chooser using the developer's licensed UE 5.8 sample. */
UCLASS()
class UUWImportGaspCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	// 设置动画导入命令的运行环境。
	UUWImportGaspCommandlet();
	// 解析导入参数并执行动画资源构建。
	virtual int32 Main(const FString& Params) override;
};
