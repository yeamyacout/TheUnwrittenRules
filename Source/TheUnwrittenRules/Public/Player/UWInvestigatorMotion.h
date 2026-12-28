#pragma once

#include "CoreMinimal.h"
#include "UWInvestigatorMotion.generated.h"

class UChooserTable;
class UPoseSearchDatabase;

UENUM(BlueprintType)
enum class EUWMotionGait : uint8
{
	Idle,
	Walk,
	Run
};

UENUM(BlueprintType)
enum class EUWMotionPhase : uint8
{
	Idle,
	Turn,
	Start,
	Move,
	Pivot,
	Stop,
	Fall,
	Land,
	HardLand,
	ExitVault
};

/** How long each transition database stays eligible, in seconds. New input can interrupt it. */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWMotionWindows
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float Start = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float CrouchStart = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float Stop = 0.32f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float RunStop = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float Pivot = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float CrouchPivot = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float Turn = 0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float Land = 0.23f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float HardLand = 0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float ExitVault = 0.24f;

	// Time to accept forward movement for a walking/running exit after the vault ends.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Motion", meta=(ClampMin="0", Units="s"))
	float ExitInputWindow = 0.22f;
};

/** Inputs for CHT_Investigator. The table chooses candidate databases, Pose Search chooses a frame. */
USTRUCT(BlueprintType)
struct THEUNWRITTENRULES_API FUWMotionQuery
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion")
	EUWMotionGait Gait = EUWMotionGait::Idle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion")
	EUWMotionPhase Phase = EUWMotionPhase::Idle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Motion")
	bool bCrouched = false;

	// 根据运动查询条件从选择表中获取姿势搜索数据库。
	bool Choose(const UChooserTable* Table, TArray<TObjectPtr<UPoseSearchDatabase>>& Out) const;
	// 比较两组运动查询条件是否一致。
	bool operator==(const FUWMotionQuery&) const = default;
};
