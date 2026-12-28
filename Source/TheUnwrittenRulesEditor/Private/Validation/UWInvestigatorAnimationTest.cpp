#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Player/UWInvestigatorCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWInvestigatorAnimationTest, "TheUnwrittenRules.Player.Animation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 检查调查员的全身与第一人称动画蓝图配置。
bool FUWInvestigatorAnimationTest::RunTest(const FString& Parameters)
{
	auto* Class = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	if (!TestNotNull(TEXT("The playable Blueprint loads"), Class))
	{
		return false;
	}

	const auto* Pawn = Class->GetDefaultObject<AUWInvestigatorCharacter>();
	auto* Body = Pawn->GetMesh();
	auto* View = Pawn->GetFirstPersonMesh();
	if (!TestNotNull(TEXT("World mesh"), Body) || !TestNotNull(TEXT("View mesh"), View)
		|| !TestNotNull(TEXT("World AnimBP"), Body->GetAnimClass()) || !TestNotNull(TEXT("View AnimBP"), View->GetAnimClass()))
	{
		return false;
	}
	TestNotNull(TEXT("Body has a skeletal mesh"), Body->GetSkeletalMeshAsset());
	TestTrue(TEXT("Body and view share a mesh"), Body->GetSkeletalMeshAsset() == View->GetSkeletalMeshAsset());
	TestTrue(TEXT("View copies its parent"), View->GetAttachParent() == Body);
	TestTrue(TEXT("Owner sees a single body"), Body->bOwnerNoSee && View->bOnlyOwnerSee);
	TestTrue(TEXT("Local warp is bound"), View->GetAnimClass()->IsChildOf(UUWInvestigatorViewAnimInstance::StaticClass()));

	const auto* Defaults = Cast<UUWInvestigatorAnimInstance>(Body->GetAnimClass()->GetDefaultObject());
	if (!TestNotNull(TEXT("Investigator AnimInstance"), Defaults))
	{
		return false;
	}
	TestTrue(TEXT("Template animation set is self-contained"), Defaults->DefaultMotion && Defaults->DefaultMotion->IsComplete());
	TestFalse(TEXT("Preferred animation path is assigned"), Defaults->PreferredMotion.IsNull());
	if (FPackageName::DoesPackageExist(Defaults->PreferredMotion.ToSoftObjectPath().GetLongPackageName()))
	{
		const auto* Set = Defaults->PreferredMotion.LoadSynchronous();
		if (!TestTrue(TEXT("Local animations are complete"), Set && Set->IsComplete()))
		{
			return false;
		}
		const FVector Grip(80, 0, 65);
		const FVector Landing(159, 0, 0);
		FVector Root, Eye;
		for (int32 Frame = 0; Frame <= 60; ++Frame)
		{
			if (!Set->SampleVault(Frame / 60.f, Grip, Landing, Root, Eye) || Root.ContainsNaN() || Eye.ContainsNaN())
			{
				AddError(TEXT("Invalid local trajectory"));
				return false;
			}
			if (Frame == 0)
			{
				TestTrue(TEXT("Starts at takeoff"), Root.IsNearlyZero() && Eye.IsNearlyZero());
			}
		}
		TestTrue(TEXT("Returns to the capsule"), Root.Equals(Landing, 0.1) && Eye.Equals(Landing, 0.1));
	}
	return true;
}

#endif
