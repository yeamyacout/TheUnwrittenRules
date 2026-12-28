#include "GameplayTags/UWGameplayTags.h"

namespace UWGameplayTags
{
	namespace Anomaly::Disposition
	{
		UE_DEFINE_GAMEPLAY_TAG(Helpful, "Anomaly.Disposition.Helpful");
		UE_DEFINE_GAMEPLAY_TAG(Neutral, "Anomaly.Disposition.Neutral");
		UE_DEFINE_GAMEPLAY_TAG(Hostile, "Anomaly.Disposition.Hostile");
	}

	namespace Ability::Anomaly
	{
		UE_DEFINE_GAMEPLAY_TAG(FeedingLamp, "Ability.Anomaly.FeedingLamp");
	}

	namespace State::Anomaly::FeedingLamp
	{
		UE_DEFINE_GAMEPLAY_TAG(Active, "State.Anomaly.FeedingLamp.Active");
	}

	namespace Event::Anomaly::FeedingLamp
	{
		UE_DEFINE_GAMEPLAY_TAG(Relight, "Event.Anomaly.FeedingLamp.Relight");
	}
}
