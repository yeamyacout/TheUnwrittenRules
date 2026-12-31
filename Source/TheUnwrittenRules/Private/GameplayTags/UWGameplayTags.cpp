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

	namespace State::Anomaly
	{
		UE_DEFINE_GAMEPLAY_TAG(Dead, "State.Anomaly.Dead");
	}

	namespace State::Anomaly::FeedingLamp
	{
		UE_DEFINE_GAMEPLAY_TAG(Active, "State.Anomaly.FeedingLamp.Active");
	}

	namespace Noise::Movement
	{
		UE_DEFINE_GAMEPLAY_TAG(Walk, "Noise.Movement.Walk");
		UE_DEFINE_GAMEPLAY_TAG(Sprint, "Noise.Movement.Sprint");
		UE_DEFINE_GAMEPLAY_TAG(Crouch, "Noise.Movement.Crouch");
		UE_DEFINE_GAMEPLAY_TAG(Vault, "Noise.Movement.Vault");
		UE_DEFINE_GAMEPLAY_TAG(Landing, "Noise.Movement.Landing");
	}

	namespace Noise::Interaction
	{
		UE_DEFINE_GAMEPLAY_TAG(Impact, "Noise.Interaction.Impact");
		UE_DEFINE_GAMEPLAY_TAG(Scrape, "Noise.Interaction.Scrape");
	}

	namespace Noise::Door
	{
		UE_DEFINE_GAMEPLAY_TAG(Root, "Noise.Door");
		UE_DEFINE_GAMEPLAY_TAG(Move, "Noise.Door.Move");
		UE_DEFINE_GAMEPLAY_TAG(Knock, "Noise.Door.Knock");
		UE_DEFINE_GAMEPLAY_TAG(Impact, "Noise.Door.Impact");
		UE_DEFINE_GAMEPLAY_TAG(Locked, "Noise.Door.Locked");
		UE_DEFINE_GAMEPLAY_TAG(Bolt, "Noise.Door.Bolt");
	}

	namespace Noise::Anomaly
	{
		UE_DEFINE_GAMEPLAY_TAG(Baton, "Noise.Anomaly.Baton");
	}

	namespace Ability::Anomaly::Watchman
	{
		UE_DEFINE_GAMEPLAY_TAG(Warn, "Ability.Anomaly.Watchman.Warn");
		UE_DEFINE_GAMEPLAY_TAG(Execute, "Ability.Anomaly.Watchman.Execute");
	}

	namespace State::Anomaly::Watchman
	{
		UE_DEFINE_GAMEPLAY_TAG(Warning, "State.Anomaly.Watchman.Warning");
		UE_DEFINE_GAMEPLAY_TAG(Executing, "State.Anomaly.Watchman.Executing");
	}

	namespace Event::Watchman
	{
		UE_DEFINE_GAMEPLAY_TAG(BatonImpact, "Event.Watchman.BatonImpact");
	}

	namespace Input
	{
		UE_DEFINE_GAMEPLAY_TAG(Interact, "Input.Interact");
		UE_DEFINE_GAMEPLAY_TAG(Throw, "Input.Throw");
		UE_DEFINE_GAMEPLAY_TAG(Root, "Input");
		UE_DEFINE_GAMEPLAY_TAG(Sprint, "Input.Sprint");
		UE_DEFINE_GAMEPLAY_TAG(Crouch, "Input.Crouch");
		UE_DEFINE_GAMEPLAY_TAG(Vault, "Input.Vault");
	}

	namespace Ability::Investigator
	{
		UE_DEFINE_GAMEPLAY_TAG(Carry, "Ability.Investigator.Carry");
		UE_DEFINE_GAMEPLAY_TAG(Interact, "Ability.Investigator.Interact");
		UE_DEFINE_GAMEPLAY_TAG(Throw, "Ability.Investigator.Throw");
		UE_DEFINE_GAMEPLAY_TAG(Sprint, "Ability.Investigator.Sprint");
		UE_DEFINE_GAMEPLAY_TAG(Crouch, "Ability.Investigator.Crouch");
		UE_DEFINE_GAMEPLAY_TAG(Vault, "Ability.Investigator.Vault");
	}

	namespace State::Investigator
	{
		UE_DEFINE_GAMEPLAY_TAG(Interacting, "State.Investigator.Interacting");
		UE_DEFINE_GAMEPLAY_TAG(Holding, "State.Investigator.Holding");
		UE_DEFINE_GAMEPLAY_TAG(HoldingHeavy, "State.Investigator.HoldingHeavy");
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
		UE_DEFINE_GAMEPLAY_TAG(CarrySpeed, "Data.Investigator.CarrySpeed");
		UE_DEFINE_GAMEPLAY_TAG(StaminaDelta, "Data.Investigator.StaminaDelta");
	}
}
