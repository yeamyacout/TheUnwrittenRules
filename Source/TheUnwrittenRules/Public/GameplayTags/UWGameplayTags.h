#pragma once

#include "NativeGameplayTags.h"

namespace UWGameplayTags
{
	namespace Anomaly::Disposition
	{
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Helpful);
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Neutral);
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Hostile);
	}

	namespace Ability::Anomaly
	{
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(FeedingLamp);
	}

	namespace State::Anomaly::FeedingLamp
	{
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Active);
	}

	namespace Event::Anomaly::FeedingLamp
	{
		THEUNWRITTENRULES_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Relight);
	}
}
