#if WITH_DEV_AUTOMATION_TESTS

#include "../InvestigatorPoseSearch.h"
#include "Animation/AnimClassInterface.h"
#include "BoneControllers/AnimNode_CopyBone.h"
#include "BoneControllers/AnimNode_FootPlacement.h"
#include "BoneControllers/AnimNode_LegIK.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Player/UWInvestigatorCharacter.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/AnimNode_PoseSearchHistoryCollector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUWInvestigatorMotionMatchingTest, "TheUnwrittenRules.Player.MotionMatching",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 验证运动匹配节点、动画数据库和姿势索引。
bool FUWInvestigatorMotionMatchingTest::RunTest(const FString& Parameters)
{
	using namespace UW::Animation;
	auto* Class = LoadClass<AUWInvestigatorCharacter>(nullptr,
		TEXT("/Game/TheUnwrittenRules/Player/Blueprints/BP_Investigator.BP_Investigator_C"));
	if (!TestNotNull(TEXT("Player Blueprint"), Class))
	{
		return false;
	}
	auto* Mesh = Class->GetDefaultObject<AUWInvestigatorCharacter>()->GetMesh();
	UClass* AnimClass = Mesh->GetAnimClass();
	if (!TestNotNull(TEXT("World animation Blueprint"), AnimClass))
	{
		return false;
	}
	const auto* Defaults = Cast<UUWInvestigatorAnimInstance>(AnimClass->GetDefaultObject());
	if (!Defaults || !TestTrue(TEXT("Motion Matching is configured"), Defaults->bEnableMotionMatching
		&& !Defaults->MotionChooser.IsNull() && Defaults->DefaultMotion && Defaults->DefaultMotion->IsComplete()))
	{
		return false;
	}
	const auto* Graph = IAnimClassInterface::GetFromClass(AnimClass);
	if (!TestNotNull(TEXT("AnimGraph"), Graph))
	{
		return false;
	}
	int32 Matchers = 0;
	int32 Collectors = 0;
	int32 FootSolvers = 0;
	int32 LegSolvers = 0;
	TSet<FName> Targets;
	for (const FStructProperty* Property : Graph->GetAnimNodeProperties())
	{
		Matchers += Property->Struct == FAnimNode_MotionMatching::StaticStruct();
		Collectors += Property->Struct == FAnimNode_PoseSearchHistoryCollector::StaticStruct();
		FootSolvers += Property->Struct == FAnimNode_FootPlacement::StaticStruct();
		LegSolvers += Property->Struct == FAnimNode_LegIK::StaticStruct();
		if (Property->Struct == FAnimNode_CopyBone::StaticStruct())
		{
			const auto* Copy = Property->ContainerPtrToValuePtr<FAnimNode_CopyBone>(Defaults);
			if (Copy->bCopyTranslation && Copy->bCopyRotation
				&& Copy->TargetBone.BoneName == FName(*(FString(TEXT("ik_")) + Copy->SourceBone.BoneName.ToString())))
			{
				Targets.Add(Copy->TargetBone.BoneName);
			}
		}
	}
	TestEqual(TEXT("One body search"), Matchers, 1);
	TestEqual(TEXT("One history collector"), Collectors, 1);
	TestEqual(TEXT("One ground solver"), FootSolvers, 1);
	TestEqual(TEXT("One two-leg solver"), LegSolvers, 1);
	TestTrue(TEXT("Both foot targets inherit the moving feet"), Targets.Contains(TEXT("ik_foot_l"))
		&& Targets.Contains(TEXT("ik_foot_r")));

	if (!FPackageName::DoesPackageExist(Defaults->MotionChooser.ToSoftObjectPath().GetLongPackageName()))
	{
		AddInfo(TEXT("Using the self-contained template because local GASP data is absent."));
		return true;
	}
	const UChooserTable* Table = Defaults->MotionChooser.LoadSynchronous();
	if (!TestNotNull(TEXT("Motion Chooser loads without the source sample mounted"), Table))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	TSet<const UAnimSequence*> Clips;
	int32 Poses = 0;
	for (const auto& Group : Groups)
	{
		TArray<TObjectPtr<UPoseSearchDatabase>> Selection;
		if (!TestTrue(Group.Name, Group.Query().Choose(Table, Selection) && Selection.Num() == 1))
		{
			return false;
		}
		const UPoseSearchDatabase* DB = Selection[0];
		if (!TestEqual(TEXT("Chooser result"), DB->GetName(), FString(TEXT("PSD_")) + Group.Name)
			|| !TestTrue(TEXT("Index covers every source and all features are finite"), VerifyIndex(DB)))
		{
			return false;
		}
		if (Group.Phase == EUWMotionPhase::Move
			&& !TestTrue(TEXT("Indexed velocity agrees with the captured forward root track"), HasConsistentVelocity(DB)))
		{
			return false;
		}
		Poses += DB->GetSearchIndex().GetNumPoses();
		for (int32 Id = 0; Id < DB->GetNumAnimationAssets(); ++Id)
		{
			const auto* Clip = Cast<UAnimSequence>(DB->GetDatabaseAnimationAsset(Id)->AnimAsset);
			if (!Clip || Clip->GetSkeleton() != Mesh->GetSkeletalMeshAsset()->GetSkeleton()
				|| !Clip->bEnableRootMotion || !Clip->bForceRootLock
				|| Clip->RootMotionRootLock != ERootMotionRootLock::RefPose || Clip->GetPlayLength() <= 0.f)
			{
				AddError(FString::Printf(TEXT("Invalid root-motion sequence in %s at %d"), Group.Name, Id));
				return false;
			}
			Clips.Add(Clip);
		}
	}
	AddInfo(FString::Printf(TEXT("Validated %d clips, %d indexed poses."), Clips.Num(), Poses));
	return true;
}

#endif
