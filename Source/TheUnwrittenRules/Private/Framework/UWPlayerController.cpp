#include "Framework/UWPlayerController.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/ConfigCacheIni.h"
#include "Player/UWInvestigatorCharacter.h"

// 从项目输入配置读取动作路径，避免在控制器中写死资产位置。
static TSoftObjectPtr<UInputAction> ReadInvestigatorAction(const TCHAR* Key)
{
	FString Path;
	GConfig->GetString(TEXT("TheUnwrittenRules.InvestigatorInput"), Key, Path, GInputIni);
	return TSoftObjectPtr<UInputAction>(FSoftObjectPath(Path));
}

// 初始化控制器类默认值，蓝图可以逐项替换输入动作。
AUWPlayerController::AUWPlayerController()
{
	if (HasAnyFlags(RF_ClassDefaultObject) && GConfig)
	{
		MoveAction = ReadInvestigatorAction(TEXT("MoveAction"));
		LookAction = ReadInvestigatorAction(TEXT("LookAction"));
		SprintAction = ReadInvestigatorAction(TEXT("SprintAction"));
		CrouchAction = ReadInvestigatorAction(TEXT("CrouchAction"));
		VaultAction = ReadInvestigatorAction(TEXT("VaultAction"));
	}
}

// 注册探索映射并绑定控制器的增强输入事件。
void AUWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer || !ensureMsgf(ExplorationContext, TEXT("Assign the exploration mapping on %s"), *GetClass()->GetName()))
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (Input && !Input->HasMappingContext(ExplorationContext))
	{
		Input->AddMappingContext(ExplorationContext, ExplorationPriority);
		RegisteredInput = Input;
	}

	auto* Enhanced = Cast<UEnhancedInputComponent>(InputComponent);
	if (!ensure(Enhanced) || BoundInput.Get() == Enhanced)
	{
		return;
	}
	BoundInput = Enhanced;

	// 移动和视角都从已加载的探索映射读取二维输入。
	auto BindAxis = [this, Enhanced](const UInputAction* Action, void (AUWPlayerController::*Handler)(const FInputActionValue&))
	{
		if (ensureMsgf(Action && Action->ValueType == EInputActionValueType::Axis2D,
			TEXT("Check 2D input %s on %s"), *GetNameSafe(Action), *GetName()))
		{
			Enhanced->BindAction(Action, ETriggerEvent::Triggered, this, Handler);
		}
	};
	BindAxis(MoveAction.Get(), &ThisClass::HandleMove);
	BindAxis(LookAction.Get(), &ThisClass::HandleLook);

	// 按住型动作统一处理开始、松开和输入取消。
	auto BindHeld = [this, Enhanced](const UInputAction* Action, void (AUWPlayerController::*Handler)(bool))
	{
		if (ensureMsgf(Action, TEXT("Check held input actions on %s"), *GetName()))
		{
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, Handler, true);
			Enhanced->BindAction(Action, ETriggerEvent::Completed, this, Handler, false);
			Enhanced->BindAction(Action, ETriggerEvent::Canceled, this, Handler, false);
		}
	};
	BindHeld(SprintAction.Get(), &ThisClass::HandleSprint);
	BindHeld(CrouchAction.Get(), &ThisClass::HandleCrouch);
	if (ensureMsgf(VaultAction.IsValid(), TEXT("Check VaultAction on %s"), *GetName()))
	{
		Enhanced->BindAction(VaultAction.Get(), ETriggerEvent::Started, this, &ThisClass::HandleVault);
	}
}

// 每次从控制器取当前角色，重生后不会向旧角色发送输入。
AUWInvestigatorCharacter* AUWPlayerController::GetInputInvestigator(bool bRelease) const
{
	auto* Investigator = GetPawn<AUWInvestigatorCharacter>();
	if (!IsValid(Investigator) || Investigator->IsConsumed() || (!bRelease && !Investigator->InputEnabled()))
	{
		return nullptr;
	}
	return Investigator;
}

// 转发移动轴，保留角色原来的移动方向和翻越限制。
void AUWPlayerController::HandleMove(const FInputActionValue& Value)
{
	if (auto* Investigator = GetInputInvestigator())
	{
		Investigator->MoveInvestigator(Value.Get<FVector2D>());
	}
}

// 转发视角轴，继续使用调查员蓝图的鼠标灵敏度。
void AUWPlayerController::HandleLook(const FInputActionValue& Value)
{
	if (auto* Investigator = GetInputInvestigator())
	{
		Investigator->LookAround(Value.Get<FVector2D>());
	}
}

// 按下时请求冲刺，完成或取消时清除冲刺意图。
void AUWPlayerController::HandleSprint(bool bHeld)
{
	if (auto* Investigator = GetInputInvestigator(!bHeld))
	{
		Investigator->SetSprintHeld(bHeld);
	}
}

// 按下时请求蹲伏，完成或取消时请求起身。
void AUWPlayerController::HandleCrouch(bool bHeld)
{
	if (auto* Investigator = GetInputInvestigator(!bHeld))
	{
		Investigator->SetCrouchHeld(bHeld);
	}
}

// 只在按键开始时请求一次翻越。
void AUWPlayerController::HandleVault()
{
	if (auto* Investigator = GetInputInvestigator())
	{
		Investigator->TryVault();
	}
}

// 移除本控制器注册的探索输入映射。
void AUWPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RegisteredInput.IsValid() && ExplorationContext)
	{
		RegisteredInput->RemoveMappingContext(ExplorationContext);
		RegisteredInput.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
