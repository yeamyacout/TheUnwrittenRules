#include "Framework/UWPlayerController.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "GameplayTags/UWGameplayTags.h"
#include "Player/UWInvestigatorCharacter.h"
#include "Player/Components/UWInteractionComponent.h"
#include "UI/UWInteractionPrompt.h"

// 注册探索映射并绑定控制器的增强输入事件。
void AUWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}

	auto* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	auto* Enhanced = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input || !Enhanced || !ExplorationContext)
	{
		UE_LOG(LogPlayerController, Error, TEXT("%s: cannot bind exploration input (subsystem=%s, component=%s, mapping=%s)."),
			*GetName(), *GetNameSafe(Input), *GetNameSafe(Enhanced), *GetNameSafe(ExplorationContext.Get()));
		return;
	}
	if (!Input->HasMappingContext(ExplorationContext))
	{
		Input->AddMappingContext(ExplorationContext, ExplorationPriority);
		RegisteredInput = Input;
	}
	if (BoundInput.Get() == Enhanced)
	{
		return;
	}

	// 按配置解析动作并检查映射与类型，错误时只跳过对应动作。
	auto ResolveAction = [this](const TCHAR* Field, const TSoftObjectPtr<UInputAction>& Reference,
		EInputActionValueType ExpectedType) -> const UInputAction*
	{
		const auto* Action = Reference.LoadSynchronous();
		if (!Action || Action->ValueType != ExpectedType || !ExplorationContext->HasMappingForInputAction(Action))
		{
			UE_LOG(LogPlayerController, Error, TEXT("%s.%s: expected a mapped %s action in %s, configured path '%s'."),
				*GetName(), Field, *UEnum::GetValueAsString(ExpectedType),
				*ExplorationContext->GetName(), *Reference.ToString());
			return nullptr;
		}
		return Action;
	};

	if (const auto* Move = ResolveAction(TEXT("MoveAction"), MoveAction, EInputActionValueType::Axis2D))
	{
		Enhanced->BindAction(Move, ETriggerEvent::Triggered, this, &ThisClass::HandleMove);
	}
	if (const auto* Look = ResolveAction(TEXT("LookAction"), LookAction, EInputActionValueType::Axis2D))
	{
		Enhanced->BindAction(Look, ETriggerEvent::Triggered, this, &ThisClass::HandleLook);
	}

	if (const auto* Distance = ResolveAction(TEXT("HoldDistanceAction"), HoldDistanceAction, EInputActionValueType::Axis1D))
	{
		Enhanced->BindAction(Distance, ETriggerEvent::Triggered, this, &ThisClass::HandleDistance);
	}

	if (const auto* Secondary = ResolveAction(TEXT("KnockAction"), KnockAction, EInputActionValueType::Boolean))
	{
		Enhanced->BindAction(Secondary, ETriggerEvent::Started, this, &ThisClass::HandleSecondaryInteraction);
	}

	TSet<const UInputAction*> Actions;
	TSet<FGameplayTag> BoundTags;
	for (int32 Index = 0; Index < AbilityInputs.Num(); ++Index)
	{
		const auto& Row = AbilityInputs[Index];
		const FString Field = FString::Printf(TEXT("AbilityInputs[%d]"), Index);
		const auto* Action = ResolveAction(*Field, Row.Action, EInputActionValueType::Boolean);
		if (!Action)
		{
			continue;
		}
		if (!Row.InputTag.MatchesTag(UWGameplayTags::Input::Root) || Row.InputTag == UWGameplayTags::Input::Root
			|| Actions.Contains(Action) || BoundTags.Contains(Row.InputTag))
		{
			UE_LOG(LogPlayerController, Error, TEXT("%s.%s: expected a unique action and Input.* tag (%s, %s)."),
				*GetName(), *Field, *Action->GetName(), *Row.InputTag.ToString());
			continue;
		}
		Actions.Add(Action);
		BoundTags.Add(Row.InputTag);
		Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ThisClass::HandleAbilityInput, Row.InputTag, true);
		Enhanced->BindAction(Action, ETriggerEvent::Completed, this, &ThisClass::HandleAbilityInput, Row.InputTag, false);
		Enhanced->BindAction(Action, ETriggerEvent::Canceled, this, &ThisClass::HandleAbilityInput, Row.InputTag, false);
	}
	BoundInput = Enhanced;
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

// 将当前输入标签和按键状态发送给正在控制的调查员。
void AUWPlayerController::HandleAbilityInput(FGameplayTag InputTag, bool bPressed)
{
	if (auto* Investigator = GetInputInvestigator(!bPressed))
	{
		Investigator->SetAbilityInput(InputTag, bPressed);
	}
}

// 滚轮只改变持物距离，不触发能力。
void AUWPlayerController::HandleDistance(const FInputActionValue& Value)
{
	if (auto* Investigator = GetInputInvestigator())
	{
		Investigator->InteractionComponent->AdjustDistance(Value.Get<float>());
	}
}

// 右键统一交给调查员，持物优先放下，空手才操作目标。
void AUWPlayerController::HandleSecondaryInteraction()
{
	if (auto* Investigator = GetInputInvestigator())
	{
		Investigator->InteractionComponent->SecondaryInteraction();
	}
}

// 从当前增强输入配置读取提示键，优先显示键鼠绑定。
FText AUWPlayerController::KeyFor(const UInputAction* Action) const
{
	const auto* Local = GetLocalPlayer();
	const auto* Subsystem = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !Action) return FText::GetEmpty();
	const auto Keys = Subsystem->QueryKeysMappedToAction(Action);
	for (const auto& Key : Keys)
	{
		if (!Key.IsGamepadKey()) return Key.GetDisplayName();
	}
	return Keys.IsEmpty() ? FText::GetEmpty() : Keys[0].GetDisplayName();
}

// 通过能力输入标签查找已绑定的动作。
FText AUWPlayerController::KeyFor(FGameplayTag Tag) const
{
	for (const auto& Row : AbilityInputs)
	{
		if (Row.InputTag == Tag) return KeyFor(Row.Action.Get());
	}
	return FText::GetEmpty();
}

// 只在本地玩家首次对准物品时创建提示，操作名称由目标提供。
void AUWPlayerController::ShowInteractionPrompt(const FText& Action, EUWInteractionHint Hint, const FText& Secondary, bool bCanThrow)
{
	if (!IsLocalController() || !GetLocalPlayer() || !InteractionPromptClass)
	{
		return;
	}
	if (Action.IsEmpty() && Secondary.IsEmpty() && !bCanThrow)
	{
		if (Prompt) Prompt->SetPrompt(FText::GetEmpty());
		return;
	}
	if (!Prompt)
	{
		Prompt = CreateWidget<UUWInteractionPrompt>(this, InteractionPromptClass);
		if (!Prompt) return;
		Prompt->AddToPlayerScreen();
	}
	FText Label = Action;
	if (!Action.IsEmpty() && Hint != EUWInteractionHint::Status)
	{
		Label = FText::Format(Hint == EUWInteractionHint::Hold ? NSLOCTEXT("UWInput", "Hold", "长按 [{0}]  {1}")
			: NSLOCTEXT("UWInput", "Use", "[{0}]  {1}"), KeyFor(UWGameplayTags::Input::Interact), Action);
	}
	if (!Secondary.IsEmpty())
	{
		const FText Key = KeyFor(KnockAction.Get());
		if (!Key.IsEmpty())
		{
			Label = Label.IsEmpty()
				? FText::Format(NSLOCTEXT("UWInput", "SecondaryOnly", "[{0}]  {1}"), Key, Secondary)
				: FText::Format(NSLOCTEXT("UWInput", "Secondary", "{0}     [{1}] {2}"), Label, Key, Secondary);
		}
	}
	if (bCanThrow)
	{
		Label = FText::Format(NSLOCTEXT("UWInput", "Throw", "{0}     [{1}]  投掷"), Label, KeyFor(UWGameplayTags::Input::Throw));
	}
	Prompt->SetPrompt(Label);
}

// 控制器跨重生存在，切换目标时先隐藏上一个调查员的提示。
void AUWPlayerController::SetPawn(APawn* InPawn)
{
	if (Prompt && InPawn != GetPawn()) Prompt->SetPrompt(FText::GetEmpty());
	Super::SetPawn(InPawn);
}

// 移除本控制器注册的探索输入映射。
void AUWPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Prompt) Prompt->RemoveFromParent();
	if (RegisteredInput.IsValid() && ExplorationContext)
	{
		RegisteredInput->RemoveMappingContext(ExplorationContext);
		RegisteredInput.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
