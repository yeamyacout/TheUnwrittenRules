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

	namespace Ability::Investigator
	{
		UE_DEFINE_GAMEPLAY_TAG(Sprint, "Ability.Investigator.Sprint");
		UE_DEFINE_GAMEPLAY_TAG(Crouch, "Ability.Investigator.Crouch");
		UE_DEFINE_GAMEPLAY_TAG(Vault, "Ability.Investigator.Vault");
	}

	namespace State::Investigator
	{
		UE_DEFINE_GAMEPLAY_TAG(Sprinting, "State.Investigator.Sprinting");
		UE_DEFINE_GAMEPLAY_TAG(Crouching, "State.Investigator.Crouching");
		UE_DEFINE_GAMEPLAY_TAG(Vaulting, "State.Investigator.Vaulting");
		UE_DEFINE_GAMEPLAY_TAG(Exhausted, "State.Investigator.Exhausted");
		UE_DEFINE_GAMEPLAY_TAG(Dead, "State.Investigator.Dead");
		UE_DEFINE_GAMEPLAY_TAG(BlockSprint, "State.Investigator.BlockSprint");
		UE_DEFINE_GAMEPLAY_TAG(BlockCrouch, "State.Investigator.BlockCrouch");
		UE_DEFINE_GAMEPLAY_TAG(BlockVault, "State.Investigator.BlockVault");
	}

	namespace Data::Investigator
	{
		UE_DEFINE_GAMEPLAY_TAG(StaminaDelta, "Data.Investigator.StaminaDelta");
	}
}
