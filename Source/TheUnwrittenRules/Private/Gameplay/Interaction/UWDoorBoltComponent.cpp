#include "Gameplay/Interaction/UWDoorBoltComponent.h"

#include "Gameplay/Interaction/UWDoor.h"

// 检测范围略大于金属滑栓，与下方的门把手分开。
UUWDoorBoltComponent::UUWDoorBoltComponent()
{
	InitBoxExtent(FVector(19.f, 5.9f, 10.f));
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

// 只有门栓可用时，才显示普通轻按提示。
FUWInteractionOption UUWDoorBoltComponent::QueryInteraction_Implementation(APawn* User) const
{
	FUWInteractionOption Option;
	const auto* Door = GetOwner<AUWDoor>();
	if (Door && Door->CanUseBolt(User))
	{
		Option.Prompt = Door->IsLocked() ? NSLOCTEXT("UWDoor", "ReleaseBolt", "解锁")
			: NSLOCTEXT("UWDoor", "SlideBolt", "上锁");
	}
	return Option;
}

// 不接受门外、门未关严或其他操作者占用时的请求。
bool UUWDoorBoltComponent::BeginInteraction_Implementation(APawn* User)
{
	const auto* Door = GetOwner<AUWDoor>();
	return Door && Door->CanUseBolt(User);
}

// 由门维护唯一的锁状态和音效。
void UUWDoorBoltComponent::CompleteInteraction_Implementation(APawn* User)
{
	if (auto* Door = GetOwner<AUWDoor>()) Door->ToggleBolt(User);
}
