#include "Gameplay/Interaction/UWDoor.h"

#include "Anomalies/Base/UWAnomalyCharacter.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/Interaction/UWDoorBoltComponent.h"
#include "Gameplay/Interaction/UWDoorDefinition.h"
#include "Gameplay/Noise/UWNoiseLibrary.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Components/UWInteractionComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace DoorNoise = UWGameplayTags::Noise::Door;

// 门洞独立于门板，用于声线穿越检测，始终保留可供寻路规划的通道。
AUWDoor::AUWDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot")));
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);

	Panel = CreateDefaultSubobject<UBoxComponent>(TEXT("Panel"));
	Panel->SetupAttachment(Hinge);
	Panel->InitBoxExtent(FVector(64, 2.5, 113));
	Panel->SetRelativeLocation(FVector(65, 0, 115));
	Panel->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Panel->SetGenerateOverlapEvents(false);
	Panel->SetCanEverAffectNavigation(false);

	Opening = CreateDefaultSubobject<UBoxComponent>(TEXT("Opening"));
	Opening->SetupAttachment(RootComponent);
	Opening->InitBoxExtent(FVector(65, 1, 115));
	Opening->SetRelativeLocation(FVector(65, 0, 115));
	Opening->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Opening->SetCollisionObjectType(UUWNoiseLibrary::DoorChannel);
	Opening->SetCollisionResponseToAllChannels(ECR_Ignore);
	Opening->SetCollisionResponseToChannel(UUWNoiseLibrary::DoorChannel, ECR_Overlap);
	Opening->SetGenerateOverlapEvents(false);
	Opening->SetCanEverAffectNavigation(false);

	// 滑栓和底座随门板运动，栓孔固定在门框上，装饰不参与碰撞和导航。
	auto AddHardware = [this](FName Name, USceneComponent* Parent)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Parent);
		Part->SetCollisionProfileName(TEXT("NoCollision"));
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};
	BoltBase = AddHardware(TEXT("BoltBase"), Hinge);
	BoltSlide = AddHardware(TEXT("BoltSlide"), BoltBase);
	BoltKeeper = AddHardware(TEXT("BoltKeeper"), RootComponent);
	BoltInteraction = CreateDefaultSubobject<UUWDoorBoltComponent>(TEXT("BoltInteraction"));
	BoltInteraction->SetupAttachment(BoltBase);
	BoltInteraction->SetRelativeLocation(FVector(0, 6, 0));
}

// 编辑器内预览门扇的初始位置。
void AUWDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ResetToInitialAngle();
}

// 关卡直接加载时不依赖构造脚本再次执行。
void AUWDoor::BeginPlay()
{
	ResetToInitialAngle();
	Super::BeginPlay();
}

// 门被移除时不把循环声留在场景中的物品上。
void AUWDoor::EndPlay(EEndPlayReason::Type Reason)
{
	StopMotion();
	Super::EndPlay(Reason);
}

// 已打开的门首次操作时朝关闭方向运动。
void AUWDoor::ResetToInitialAngle()
{
	const bool bHasBolt = LockType == EUWDoorLockType::InsideBolt && Definition;
	if (LockType == EUWDoorLockType::None) bLocked = false;
	const float Initial = bHasBolt && bLocked ? 0.f : InitialAngle;
	ApplyAngle(Definition ? FMath::Clamp(Initial, 0.f, Definition->OpenAngle) : 0.f);
	bOpenNext = Angle <= 0.f;

	const float Side = bReverseBoltSide ? -1.f : 1.f;
	const FTransform Mount(FQuat::Identity, FVector(109, Side * 2.5f, 142), FVector(1, Side, 1));
	BoltBase->SetRelativeTransform(Mount);
	BoltKeeper->SetRelativeTransform(Mount);
	BoltBase->SetStaticMesh(bHasBolt ? Definition->BoltBaseMesh.Get() : nullptr);
	BoltSlide->SetStaticMesh(bHasBolt ? Definition->BoltSlideMesh.Get() : nullptr);
	BoltKeeper->SetStaticMesh(bHasBolt ? Definition->BoltKeeperMesh.Get() : nullptr);
	BoltInteraction->SetCollisionEnabled(bHasBolt ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	PlaceBolt(bLocked ? 1.f : 0.f);
}

// 获取门洞中心，操作过程中不随门板偏转。
FVector AUWDoor::GetDoorwayCenter() const
{
	return Opening->GetComponentLocation();
}

// 根据实例缩放计算门洞净宽。
float AUWDoor::GetDoorWidth() const
{
	return Opening->GetScaledBoxExtent().X * 2.f;
}

// 以门缝的投影宽度插值，达到直角后完全透声。
float AUWDoor::Transmission() const
{
	const float Gap = FMath::Sin(FMath::DegreesToRadians(FMath::Min(Angle, 90.f)));
	return Definition ? FMath::Lerp(Definition->ClosedTransmission, 1.f, Gap) : 1.f;
}

// 门扇、门栓和操作者互斥，避免同一帧开启两个操作。
bool AUWDoor::CanStartInteraction() const
{
	return Definition && !IsMoving() && BoltTimeLeft <= 0.f && !OperatorPawn.IsValid();
}

// 快速开合期间不允许第二个操作者接管门。
FUWInteractionOption AUWDoor::QueryInteraction_Implementation(APawn* User) const
{
	FUWInteractionOption Option;
	if (!CanStartInteraction()) return Option;
	Option.Prompt = bLocked ? NSLOCTEXT("UWDoor", "Locked", "已上锁")
		: bOpenNext ? NSLOCTEXT("UWDoor", "OpenHint", "开门（轻按快，长按慢）")
		: NSLOCTEXT("UWDoor", "CloseHint", "关门（轻按快，长按慢）");
	Option.bShowPrimaryKey = !bLocked;
	Option.SecondaryPrompt = NSLOCTEXT("UWDoor", "Knock", "敲门");
	Option.HoldSeconds = Definition->HoldSeconds;
	Option.bTapOrHold = true;
	return Option;
}

// 按下时只记录操作者，避免长按之前先触发快开。
bool AUWDoor::BeginInteraction_Implementation(APawn* User)
{
	if (!HasAuthority() || !IsValid(User) || !CanStartInteraction()) return false;
	OperatorPawn = User;
	bHeld = false;
	return true;
}

// 只有首次越过长按阈值才驱动门轴。
void AUWDoor::UpdateInteraction_Implementation(APawn* User, float Progress)
{
	if (!User || OperatorPawn.Get() != User || bHeld || Progress < 1.f) return;
	bHeld = true;
	StartMotion(bOpenNext, true, Definition->SlowPushStrength);
}

// 松手时按照长按判定结果停车或启动快速运动。
void AUWDoor::CompleteInteraction_Implementation(APawn* User)
{
	if (!User || OperatorPawn.Get() != User) return;
	if (bHeld)
	{
		bHeld = false;
		StopMotion();
	}
	else StartMotion(bOpenNext, false, Definition->FastPushStrength);
}

// 超距、失控或死亡时只中断当前操作。
void AUWDoor::CancelInteraction_Implementation(APawn* User)
{
	if (OperatorPawn.Get() != User) return;
	OperatorPawn.Reset();
	bHeld = false;
	StopMotion();
}

// 次要输入和现有蓝图节点共用同一套敲门校验。
bool AUWDoor::SecondaryInteraction_Implementation(APawn* User)
{
	return Knock(User);
}

// 门锁不阻止敲门，短间隔防止一次操作重复触发。
bool AUWDoor::Knock(APawn* User)
{
	if (!HasAuthority() || !IsValid(User) || !CanStartInteraction() || GetWorld()->GetTimeSeconds() < NextKnock) return false;
	NextKnock = GetWorld()->GetTimeSeconds() + .25;
	Emit(Definition->Knock, DoorNoise::Knock);
	return true;
}

// 蓝图设置门锁时立即同步外观，不把剧情操作记作玩家发声。
void AUWDoor::SetLocked(bool bNewLocked)
{
	if (!HasAuthority() || LockType == EUWDoorLockType::None) return;
	if (bNewLocked && LockType == EUWDoorLockType::InsideBolt && Angle != 0.f) return;
	bLocked = bNewLocked;
	if (BoltTimeLeft > 0.f)
	{
		BoltTimeLeft = 0.f;
		SetActorTickEnabled(false);
	}
	PlaceBolt(bLocked ? 1.f : 0.f);
	if (bLocked)
	{
		OperatorPawn.Reset();
		bHeld = false;
		StopMotion();
	}
}

// 以门框本地坐标判断内侧，避免从门外绕过门板边缘拨动门栓。
bool AUWDoor::CanUseBolt(const APawn* User) const
{
	if (!IsValid(User) || !User->IsPlayerControlled() || !CanStartInteraction()
		|| LockType != EUWDoorLockType::InsideBolt || Angle != 0.f) return false;
	const auto* Interaction = User->FindComponentByClass<UUWInteractionComponent>();
	if (Interaction && !Interaction->HasFreeHand()) return false;
	const double LocalY = GetActorTransform().InverseTransformPosition(User->GetActorLocation()).Y;
	return (bReverseBoltSide ? -LocalY : LocalY) > Panel->GetUnscaledBoxExtent().Y;
}

// 按下时先锁住这次操作，滑动期间不允许开门或再次拨动。
void AUWDoor::ToggleBolt(APawn* User)
{
	if (!HasAuthority() || !CanUseBolt(User)) return;
	bLocked = !bLocked;
	BoltTimeLeft = Definition->BoltDuration;
	SetActorTickEnabled(true);
	Emit(bLocked ? Definition->BoltLock : Definition->BoltUnlock, DoorNoise::Bolt);
}

// 模型保留共同原点，锁定时滑栓向门框伸出九厘米。
void AUWDoor::PlaceBolt(float Alpha)
{
	BoltSlide->SetRelativeLocation(FVector(9.f * Alpha, 0, 0));
}

// 门被短暂占用时允许重试，静止后按下一步实际碰撞判断是否受阻。
EUWDoorPassageResult AUWDoor::RequestPassage(APawn* User)
{
	using EResult = EUWDoorPassageResult;
	if (!HasAuthority() || !IsValid(User) || !Definition) return EResult::Blocked;
	if (IsPassable() && (!IsMoving() || bOpening)) return EResult::Passable;
	if (!CanStartInteraction()) return EResult::Waiting;
	const auto* Body = Cast<AUWAnomalyCharacter>(User);
	const float Strength = Body && Body->AnomalyDefinition ? Body->AnomalyDefinition->DoorPushStrength : 0.f;
	if (bLocked || GetWorld()->GetTimeSeconds() < RetryPushAfter || !CanPushOpen(Strength)) return EResult::Blocked;

	StartMotion(true, false, Strength, User);
	return EResult::Waiting;
}

// 设置开合方向、角速度和本轮声音的归属。
void AUWDoor::StartMotion(bool bOpen, bool bSlow, float Strength, APawn* AIUser)
{
	bAI = AIUser != nullptr;
	if (AIUser) OperatorPawn = AIUser;
	PushStrength = Strength;
	StalledTime = 0.f;
	LandingWait = 0.f;
	if (bLocked)
	{
		Emit(Definition->Locked, DoorNoise::Locked);
		StopMotion();
		return;
	}
	bOpening = bOpen;
	Speed = bSlow ? Definition->SlowSpeed : Definition->FastSpeed;
	SetActorTickEnabled(true);
	Emit(bSlow ? Definition->Slow : Definition->Fast, DoorNoise::Move, 1.f, true);
}

// 松手或到达端点后关闭更新，下次操作反向运动。
void AUWDoor::StopMotion()
{
	if (IsMoving())
	{
		bOpenNext = Angle <= 0.f || (!bOpening && Angle < Definition->OpenAngle);
		Speed = 0.f;
		SetActorTickEnabled(false);
		if (SwingAudio.IsValid()) SwingAudio->FadeOut(.08f, 0.f);
		SwingAudio.Reset();
	}
	StopScrape();
	if (!bHeld) OperatorPawn.Reset();
	bAI = false;
}

// 实例反向开启只改变旋转符号，交互和透声都使用正角度。
void AUWDoor::ApplyAngle(float NewAngle)
{
	Angle = NewAngle;
	Hinge->SetRelativeRotation(FRotator(0., bReverseSwing ? -Angle : Angle, 0.));
}

// 每步最多一度，避免低帧率下整块门板越过薄障碍。
void AUWDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (BoltTimeLeft > 0.f)
	{
		BoltTimeLeft = FMath::Max(0.f, BoltTimeLeft - DeltaSeconds);
		const float Alpha = FMath::SmoothStep(0.f, Definition->BoltDuration, BoltTimeLeft);
		PlaceBolt(bLocked ? 1.f - Alpha : Alpha);
		if (BoltTimeLeft == 0.f) SetActorTickEnabled(false);
		return;
	}
	if (!IsMoving()) return;
	if ((bHeld || bAI) && !OperatorPawn.IsValid())
	{
		StopMotion();
		return;
	}
	AdvancePanel(DeltaSeconds);
}

// 门本身为调查声源，巡夜人自主开门时不再把自己引回门口。
void AUWDoor::Emit(const FUWDoorSound& Sound, FGameplayTag Tag, float Strength, bool bMovingSound)
{
	const FVector Point = Tag == DoorNoise::Bolt ? BoltInteraction->GetComponentLocation()
		: Hinge->GetComponentTransform().TransformPosition(FVector(110, 0, 106));
	if (Sound.Sound && GetNetMode() != NM_DedicatedServer)
	{
		const float Gain = Sound.Volume * Strength * UUWNoiseLibrary::ListenerTransmission(this, Point);
		auto* Audio = UGameplayStatics::SpawnSoundAtLocation(this, Sound.Sound, Point, FRotator::ZeroRotator,
			Gain, 1.f, 0.f, Definition->Attenuation);
		if (bMovingSound) SwingAudio = Audio;
	}
	if (!bAI)
	{
		UUWNoiseLibrary::ReportGameplayNoise(this, Point, Tag, Sound.Loudness, Sound.Range * Strength);
	}
}
