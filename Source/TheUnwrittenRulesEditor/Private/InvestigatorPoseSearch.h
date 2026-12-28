#pragma once

#include "InvestigatorBlendSpaces.h"
#include "Player/UWInvestigatorMotion.h"
#include "AssetCompilingManager.h"
#include "BoolColumn.h"
#include "Chooser.h"
#include "EnumColumn.h"
#include "ObjectChooser_Asset.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchDerivedData.h"
#include "PoseSearch/PoseSearchIndex.h"
#include "PoseSearch/PoseSearchFeatureChannel_Trajectory.h"
#include "PoseSearch/PoseSearchNormalizationSet.h"
#include "PoseSearch/PoseSearchSchema.h"

namespace UW::Animation
{
	struct FInvestigatorGroup
	{
		EUWMotionGait Gait;
		EUWMotionPhase Phase;
		bool bCrouched;
		const TCHAR* Name;

		// 将动画分组转换为运动匹配查询条件。
		FUWMotionQuery Query() const
		{
			FUWMotionQuery Result;
			Result.Gait = Gait;
			Result.Phase = Phase;
			Result.bCrouched = bCrouched;
			return Result;
		}
	};

	// Dense CMC groups used by the investigator. Run matches the character's 470 cm/s top speed.
	// Crouching has its own stride set. Falling has no jump input or takeoff animation.
	inline constexpr FInvestigatorGroup Groups[] =
	{
		{EUWMotionGait::Idle, EUWMotionPhase::Idle, false, TEXT("Stand_Idles")},
		{EUWMotionGait::Idle, EUWMotionPhase::Turn, false, TEXT("Stand_TurnInPlace")},
		{EUWMotionGait::Walk, EUWMotionPhase::Start, false, TEXT("Stand_Walk_Starts")},
		{EUWMotionGait::Walk, EUWMotionPhase::Move, false, TEXT("Stand_Walk_Loops")},
		{EUWMotionGait::Walk, EUWMotionPhase::Pivot, false, TEXT("Stand_Walk_Pivots")},
		{EUWMotionGait::Walk, EUWMotionPhase::Stop, false, TEXT("Stand_Walk_Stops")},
		{EUWMotionGait::Walk, EUWMotionPhase::ExitVault, false, TEXT("Stand_Walk_FromTraversal")},
		{EUWMotionGait::Run, EUWMotionPhase::Start, false, TEXT("Stand_Run_Starts")},
		{EUWMotionGait::Run, EUWMotionPhase::Move, false, TEXT("Stand_Run_Loops")},
		{EUWMotionGait::Run, EUWMotionPhase::Pivot, false, TEXT("Stand_Run_Pivots")},
		{EUWMotionGait::Run, EUWMotionPhase::Stop, false, TEXT("Stand_Run_Stops")},
		{EUWMotionGait::Run, EUWMotionPhase::ExitVault, false, TEXT("Stand_Run_FromTraversal")},
		{EUWMotionGait::Idle, EUWMotionPhase::Idle, true, TEXT("Crouch_Idles")},
		{EUWMotionGait::Idle, EUWMotionPhase::Turn, true, TEXT("Crouch_TurnInPlace")},
		{EUWMotionGait::Walk, EUWMotionPhase::Start, true, TEXT("Crouch_Walk_Starts")},
		{EUWMotionGait::Walk, EUWMotionPhase::Move, true, TEXT("Crouch_Walk_Loops")},
		{EUWMotionGait::Walk, EUWMotionPhase::Pivot, true, TEXT("Crouch_Walk_Pivots")},
		{EUWMotionGait::Walk, EUWMotionPhase::Stop, true, TEXT("Crouch_Walk_Stops")},
		{EUWMotionGait::Idle, EUWMotionPhase::Fall, false, TEXT("Jumps")},
		{EUWMotionGait::Idle, EUWMotionPhase::Land, false, TEXT("Stand_Idle_Lands_Light")},
		{EUWMotionGait::Idle, EUWMotionPhase::HardLand, false, TEXT("Stand_Idle_Lands_Heavy")},
		{EUWMotionGait::Walk, EUWMotionPhase::Land, false, TEXT("Stand_Walk_Lands_Light")},
		{EUWMotionGait::Walk, EUWMotionPhase::HardLand, false, TEXT("Stand_Walk_Lands_Heavy")},
		{EUWMotionGait::Run, EUWMotionPhase::Land, false, TEXT("Stand_Run_Lands_Light")},
		{EUWMotionGait::Run, EUWMotionPhase::HardLand, false, TEXT("Stand_Run_Lands_Heavy")},
	};

	// 检查姿势搜索索引是否覆盖源动画且数值有效。
	inline bool VerifyIndex(const UPoseSearchDatabase* DB)
	{
		using namespace UE::PoseSearch;
		if (!DB || !DB->Schema || DB->Schema->SchemaCardinality <= 0 || DB->GetNumAnimationAssets() == 0)
		{
			return false;
		}
		const auto Result = FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex(DB,
			ERequestAsyncBuildFlag::NewRequest | ERequestAsyncBuildFlag::WaitForCompletion);
		if (Result != EAsyncBuildIndexResult::Success)
		{
			return false;
		}
		const FSearchIndex& Index = DB->GetSearchIndex();
		const int32 Dimensions = DB->Schema->SchemaCardinality;
		TSet<int32> Sources;
		for (const FSearchIndexAsset& Segment : Index.Assets)
		{
			const int32 Source = Segment.GetSourceAssetIdx();
			if (Source < 0 || Source >= DB->GetNumAnimationAssets() || Segment.GetNumPoses() <= 0)
			{
				return false;
			}
			Sources.Add(Source);
		}
		if (Index.GetNumPoses() <= 0 || Sources.Num() != DB->GetNumAnimationAssets()
			|| Index.WeightsSqrt.Num() != Dimensions)
		{
			return false;
		}
		TArray<float> Scratch;
		for (int32 Pose = 0; Pose < Index.GetNumPoses(); ++Pose)
		{
			const auto Values = Index.GetPoseValuesSafe(Pose, Scratch);
			if (Values.Num() != Dimensions)
			{
				return false;
			}
			for (float Value : Values)
			{
				if (!FMath::IsFinite(Value))
				{
					return false;
				}
			}
		}
		return true;
	}

	// 对比索引中的预测速度和动画根运动速度。
	inline bool HasConsistentVelocity(const UPoseSearchDatabase* DB)
	{
		const auto* Channel = DB->Schema->FindFirstChannelOfType<UPoseSearchFeatureChannel_Trajectory>();
		if (!Channel)
		{
			return false;
		}
		const auto& Index = DB->GetSearchIndex();
		for (const auto& Range : Index.Assets)
		{
			const auto* Entry = DB->GetDatabaseAnimationAsset(Range.GetSourceAssetIdx());
			const auto* Clip = Cast<UAnimSequence>(Entry->AnimAsset);
			if (!Clip || !Clip->GetName().EndsWith(TEXT("_Loop_F")))
			{
				continue;
			}
			const double Length = Clip->GetPlayLength();
			const FVector Travel = Clip->ExtractRootMotionFromRange(0.0, Length, FAnimExtractContext()).GetTranslation();
			const FVector Velocity = Travel / Length;
			TArray<float> Scratch;
			FVector Indexed = FVector::ZeroVector;
			for (int32 Pose = Range.GetFirstPoseIdx(); Pose < Range.GetFirstPoseIdx() + Range.GetNumPoses(); ++Pose)
			{
				Indexed += Channel->GetEstimatedFutureRootMotionVelocity(Index.GetPoseValuesSafe(Pose, Scratch));
			}
			Indexed /= Range.GetNumPoses();
			// Distinguish missing, doubled and reversed trajectories from normal stride variation.
			return Velocity.Size2D() > 50.0 && (Indexed - Velocity).Size2D() < 0.15 * Velocity.Size2D();
		}
		return false;
	}

	// 为目标骨骼复制并调整姿势搜索配置。
	// Reuse the sample's actual trajectory, pose, weights and sampling times on Manny.
	inline UPoseSearchSchema* RetargetSchema(const UPoseSearchSchema* Original, USkeleton* Skeleton,
		const FString& PackageName)
	{
		if (!Original || Original->GetRoledSkeletons().Num() != 1 || FPackageName::DoesPackageExist(PackageName))
		{
			return nullptr;
		}
		auto* Schema = DuplicateObject<UPoseSearchSchema>(Original, CreatePackage(*PackageName),
			*FPackageName::GetShortName(PackageName));
		Schema->SetFlags(RF_Public | RF_Standalone);
		auto* Role = Schema->GetRoledSkeleton(Original->GetDefaultRole());
		if (!Role)
		{
			return nullptr;
		}
		Role->Skeleton = Skeleton;
		Role->MirrorDataTable = nullptr;
		Schema->PostEditChange();
		FAssetRegistryModule::AssetCreated(Schema);
		return Schema->SchemaCardinality == Original->SchemaCardinality && Save(Schema) ? Schema : nullptr;
	}

	// 为姿势搜索数据库设置搜索配置和动画条目。
	inline void ConfigureDatabase(UPoseSearchDatabase* DB, const UPoseSearchDatabase* Original)
	{
		DB->BaseCostBias = Original->BaseCostBias;
		DB->ContinuingPoseCostBias = Original->ContinuingPoseCostBias;
		DB->LoopingCostBias = Original->LoopingCostBias;
		DB->ExcludeFromDatabaseParameters = Original->ExcludeFromDatabaseParameters;
		DB->AdditionalExtrapolationTime = Original->AdditionalExtrapolationTime;
		DB->Tags = Original->Tags;
		DB->PoseSearchMode = Original->PoseSearchMode;
		DB->NumberOfPrincipalComponents = Original->NumberOfPrincipalComponents;
		DB->KDTreeMaxLeafSize = Original->KDTreeMaxLeafSize;
		DB->KDTreeQueryNumNeighbors = Original->KDTreeQueryNumNeighbors;
		DB->PosePruningSimilarityThreshold = Original->PosePruningSimilarityThreshold;
		DB->PCAValuesPruningSimilarityThreshold = Original->PCAValuesPruningSimilarityThreshold;
		DB->KDTreeQueryNumNeighborsWithDuplicates = Original->KDTreeQueryNumNeighborsWithDuplicates;
	}

	// 给选择表添加绑定到查询字段的枚举筛选列。
	inline FEnumColumn& AddEnumFilter(FInstancedStruct& Column, FName Name, UEnum* Type)
	{
		Column.InitializeAs(FEnumColumn::StaticStruct());
		auto& Filter = Column.GetMutable<FEnumColumn>();
		Filter.InputValue.InitializeAs(FEnumContextProperty::StaticStruct());
		auto& Binding = Filter.InputValue.GetMutable<FEnumContextProperty>().Binding;
		Binding.ContextIndex = 0;
		Binding.PropertyBindingChain = {Name};
		Binding.Enum = Type;
		Binding.DisplayName = Name.ToString();
		return Filter;
	}

	// 为筛选列追加当前行的枚举值。
	inline void AddEnumCell(FEnumColumn& Filter, uint8 Value)
	{
		auto& Cell = Filter.RowValues.AddDefaulted_GetRef();
		Cell.Comparison = EEnumColumnCellValueComparison::MatchEqual;
		Cell.Value = Value;
		Cell.ValueName = Filter.InputValue.Get<FEnumContextProperty>().Binding.Enum->GetNameByValue(Value);
	}

	// 创建并保存按步态、运动阶段和蹲伏状态筛选的选择表。
	// Publish the table last. An incomplete import cannot activate the Motion Matching branch.
	inline bool PublishChooser(const FString& PackageName, TConstArrayView<UPoseSearchDatabase*> Databases)
	{
		if (Databases.Num() != UE_ARRAY_COUNT(Groups) || FPackageName::DoesPackageExist(PackageName))
		{
			return false;
		}
		auto* Table = NewAsset<UChooserTable>(PackageName);
		Table->Version = UChooserTable::CurrentVersion;
		Table->ResultType = EObjectChooserResultType::ObjectResult;
		Table->OutputObjectType = UPoseSearchDatabase::StaticClass();

		FInstancedStruct& Parameter = Table->ContextData.AddDefaulted_GetRef();
		Parameter.InitializeAs(FContextObjectTypeStruct::StaticStruct());
		auto& Context = Parameter.GetMutable<FContextObjectTypeStruct>();
		Context.Struct = FUWMotionQuery::StaticStruct();
		Context.Direction = EContextObjectDirection::Read;

		Table->ColumnsStructs.SetNum(3);
		auto& Gait = AddEnumFilter(Table->ColumnsStructs[0],
			GET_MEMBER_NAME_CHECKED(FUWMotionQuery, Gait), StaticEnum<EUWMotionGait>());
		auto& Phase = AddEnumFilter(Table->ColumnsStructs[1],
			GET_MEMBER_NAME_CHECKED(FUWMotionQuery, Phase), StaticEnum<EUWMotionPhase>());
		Table->ColumnsStructs[2].InitializeAs(FBoolColumn::StaticStruct());
		auto& Crouch = Table->ColumnsStructs[2].GetMutable<FBoolColumn>();
		Crouch.InputValue.InitializeAs(FBoolContextProperty::StaticStruct());
		auto& Binding = Crouch.InputValue.GetMutable<FBoolContextProperty>().Binding;
		Binding.ContextIndex = 0;
		Binding.PropertyBindingChain = {GET_MEMBER_NAME_CHECKED(FUWMotionQuery, bCrouched)};
		Binding.DisplayName = TEXT("Crouched");

		Table->DisabledRows.Init(false, Databases.Num());
		for (int32 Index = 0; Index < Databases.Num(); ++Index)
		{
			const auto& Group = Groups[Index];
			AddEnumCell(Gait, uint8(Group.Gait));
			AddEnumCell(Phase, uint8(Group.Phase));
			Crouch.RowValuesWithAny.Add(Group.bCrouched ? EBoolColumnCellValue::MatchTrue
				: EBoolColumnCellValue::MatchFalse);
			auto& Result = Table->ResultsStructs.AddDefaulted_GetRef();
			Result.InitializeAs(FAssetChooser::StaticStruct());
			Result.GetMutable<FAssetChooser>().Asset = Databases[Index];
		}

		Table->Compile(true);
		Table->PostEditChange();
		for (int32 Index = 0; Index < Databases.Num(); ++Index)
		{
			TArray<TObjectPtr<UPoseSearchDatabase>> Selection;
			if (!Groups[Index].Query().Choose(Table, Selection) || Selection.Num() != 1
				|| Selection[0] != Databases[Index])
			{
				return false;
			}
		}
		return Save(Table);
	}
}
