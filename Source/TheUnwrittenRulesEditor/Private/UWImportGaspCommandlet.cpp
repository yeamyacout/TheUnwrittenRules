#include "UWImportGaspCommandlet.h"

#include "AnimPose.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "InvestigatorBlendSpaces.h"
#include "InvestigatorPoseSearch.h"
#include "Misc/Paths.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "PoseSearch/PoseSearchAnimNotifies.h"
#include "Retargeter/IKRetargetProcessor.h"
#include "Retargeter/IKRetargeter.h"

DEFINE_LOG_CATEGORY_STATIC(LogUWImport, Log, All);

namespace UW::Animation
{
	const FString OutputPath = TEXT("/Game/TheUnwrittenRules/Player/Animations/LocalGASP/");
	const FString MatchingPath = OutputPath + TEXT("MotionMatching/");
	const FString SourceRoot = TEXT("/Game/Characters/UEFN_Mannequin/");
	const FString RigRoot = TEXT("/Game/Characters/UE5_Mannequins/");

	// Limit package resolution to the two sample character folders. Never save their packages.
	struct FSampleMount
	{
		TRefCountPtr<UE::PackageName::IMountPoint> Mount;

		// 临时挂载示例工程的指定资源目录。
		FSampleMount(const FString& Root, const FString& ExternalContent)
		{
			Mount = FPackageName::RegisterMountPoint(Root, ExternalContent / Root.RightChop(6));
		}
		// 释放导入期间注册的临时挂载点。
		~FSampleMount()
		{
			if (Mount)
			{
				FPackageName::UnRegisterMountPoint(Mount);
			}
		}
	};

	// 根据包路径加载指定类型的资源。
	template<typename T>
	T* Load(const FString& Package)
	{
		return LoadObject<T>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
	}

	// Estimate the stride after IK from planted toes. Retargeting the original root alone
	// systematically underestimates cadence on some of Manny's lateral strides.
	struct FStrideSampler
	{
		FVector Previous[2]{};
		TArray<FVector> Contacts;

		// 记录脚尖连续贴地时的移动速度。
		void Sample(int32 Side, const FVector& Toe, double FramesPerSecond, bool bFirst)
		{
			if (!bFirst && Toe.Z < 5.0 && Previous[Side].Z < 5.0)
			{
				Contacts.Add((Previous[Side] - Toe) * FramesPerSecond);
			}
			Previous[Side] = Toe;
		}

		// 结合脚尖接触速度和根运动估算步幅速度。
		double Speed(const FVector& Travel, double Seconds) const
		{
			const double Nominal = Travel.Size2D() / Seconds;
			if (Contacts.Num() < 5)
			{
				return Nominal;
			}
			const FVector Direction = Travel.GetSafeNormal2D();
			TArray<double> Speeds;
			for (const FVector& Contact : Contacts)
			{
				Speeds.Add(FVector::DotProduct(Contact, Direction));
			}
			Speeds.Sort();
			return FMath::Clamp(Speeds[Speeds.Num() / 2], Nominal * 0.85, Nominal * 1.15);
		}
	};

	struct FMotionImporter
	{
		USkeletalMesh* Source = nullptr;
		USkeletalMesh* Manny = nullptr;
		FRetargetProfile Profile;
		FIKRetargetProcessor Processor;
		FRuntimeVectorCurve RootTrack;
		FRuntimeVectorCurve HeadTrack;
		FRuntimeVectorCurve WarpTrack;
		FVector2D ReferenceGrip = FVector2D::ZeroVector;

		// 在指定动作进度写入向量曲线的关键帧。
		static void AddKey(FRuntimeVectorCurve& Curve, float Phase, const FVector& Value)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Curve.GetRichCurve(Axis)->AddKey(Phase, Value[Axis]);
			}
		}

		// 记录翻越过程中的位移与头部偏移曲线。
		// The standing hurdle has a two-hand plant followed by a two-foot landing. Keep the
		// motion in clip space until we know which rail (height, reach and depth) we are crossing.
		void RecordVaultKey(int32 Index, int32 Last, const FVector& Travel, const FVector& HeadOffset)
		{
			const float Phase = float(Index) / Last;
			const float Reach = FMath::SmoothStep(0.03f, 0.23f, Phase);
			const float Lift = FMath::SmoothStep(0.22f, 0.32f, Phase);
			const float Land = FMath::SmoothStep(0.47f, 0.68f, Phase);
			AddKey(RootTrack, Phase, FVector(Travel.Y, 0, Travel.Z));
			AddKey(HeadTrack, Phase, FVector(HeadOffset.Y, 0, HeadOffset.Z));
			AddKey(WarpTrack, Phase, FVector(Reach - Land, Lift - Land, Land));
		}

		// 加载动画重定向所需的骨骼和资源。
		bool Initialize()
		{
			Source = Load<USkeletalMesh>(SourceRoot + TEXT("Meshes/SKM_UEFN_Mannequin"));
			Manny = Load<USkeletalMesh>(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
			UIKRetargeter* Rig = Load<UIKRetargeter>(RigRoot + TEXT("Rigs/RTG_UEFN_to_UE5_Mannequin"));
			if (!Source || !Manny || !Rig)
			{
				return false;
			}
			Profile.FillProfileWithAssetSettings(Rig);
			FRetargetInitParameters Init;
			Init.SourceSkeletalMesh = Source;
			Init.TargetSkeletalMesh = Manny;
			Init.RetargeterAsset = Rig;
			Init.CustomProfile = &Profile;
			Processor.Initialize(Init);
			return Processor.IsInitialized();
		}

		// 重定向指定动画并按需要调整移动速度和翻越数据。
		UAnimSequence* Import(const FString& Clip, float DesiredSpeed = 0.f, bool bVault = false, UAnimSequence* MatchingClip = nullptr)
		{
			UAnimSequence* Input = MatchingClip ? MatchingClip : Load<UAnimSequence>(SourceRoot + TEXT("Animations/") + Clip);
			if (!Input || Input->GetNumberOfSampledKeys() < 2 || Input->GetSkeleton() != Source->GetSkeleton())
			{
				UE_LOG(LogUWImport, Error, TEXT("Missing or incompatible GASP clip: %s"), *Clip);
				return nullptr;
			}
			const FRetargetSkeleton& From = Processor.GetSkeleton(ERetargetSourceOrTarget::Source);
			const FRetargetSkeleton& To = Processor.GetSkeleton(ERetargetSourceOrTarget::Target);
			FAnimPoseEvaluationOptions Options;
			Options.OptionalSkeletalMesh = Source;
			Options.bEvaluateCurves = false;
			const FFrameRate Rate = Input->GetSamplingFrameRate();
			// Trim the settled tail of the hurdle. The AnimGraph blends back to locomotion on landing.
			const int32 End = Input->GetNumberOfSampledKeys() - 1;
			const int32 Last = bVault ? FMath::RoundToInt(End * 0.76f) : End;
			const int32 HeadIndex = To.FindBoneIndexByName(TEXT("head"));
			const int32 FingerL = To.FindBoneIndexByName(TEXT("middle_01_l"));
			const int32 FingerR = To.FindBoneIndexByName(TEXT("middle_01_r"));
			if (bVault && (HeadIndex == INDEX_NONE || FingerL == INDEX_NONE || FingerR == INDEX_NONE))
			{
				return nullptr;
			}
			FVector FirstHead = FVector::ZeroVector;
			const int32 BallL = To.FindBoneIndexByName(TEXT("ball_l"));
			const int32 BallR = To.FindBoneIndexByName(TEXT("ball_r"));
			FStrideSampler Stride;
			Processor.OnPlaybackReset();

			TArray<FTransform> SourcePose;
			SourcePose.SetNum(From.BoneNames.Num());
			TArray<FRawAnimSequenceTrack> Tracks;
			Tracks.SetNum(To.BoneNames.Num());
			FVector Origin = FVector::ZeroVector;
			FVector Travel = FVector::ZeroVector;
			for (int32 Index = 0; Index <= Last; ++Index)
			{
				FAnimPose Pose;
				UAnimPoseExtensions::GetAnimPoseAtFrame(Input, Index, Options, Pose);
				if (!Pose.IsValid())
				{
					return nullptr;
				}
				for (int32 Bone = 0; Bone < SourcePose.Num(); ++Bone)
				{
					SourcePose[Bone] = UAnimPoseExtensions::GetBonePose(Pose, From.BoneNames[Bone], EAnimPoseSpaces::World);
					// Component-space translations already include inherited scale. The IK
					// processor requires unit scale, just like UE's batch retarget operation.
					SourcePose[Bone].SetScale3D(FVector::OneVector);
				}
				Processor.ApplySourceScaleToPose(SourcePose);
				Processor.UpdateOpsFromAnimSequence(Input, Index * Rate.AsInterval());
				FRetargetRunParameters Step;
				Step.SourceGlobalPose = &SourcePose;
				Step.Profile = &Profile;
				Step.DeltaTime = Rate.AsInterval();
				const TArray<FTransform>& Global = Processor.RunRetargeter(Step);
				TArray<FTransform> Local = Global;
				To.UpdateLocalTransformsBelowBone(0, Local, Global);
				if (Index == 0)
				{
					Origin = Global[0].GetTranslation();
				}
				Travel = Global[0].GetTranslation() - Origin;
				if (DesiredSpeed > 0.f && BallL != INDEX_NONE && BallR != INDEX_NONE)
				{
					Stride.Sample(0, Global[BallL].GetTranslation() - Global[0].GetTranslation(), Rate.AsDecimal(), Index == 0);
					Stride.Sample(1, Global[BallR].GetTranslation() - Global[0].GetTranslation(), Rate.AsDecimal(), Index == 0);
				}
				if (bVault)
				{
					const FVector Head = Global[HeadIndex].GetTranslation() - Global[0].GetTranslation();
					if (Index == 0)
					{
						FirstHead = Head;
					}
					if (Index == FMath::RoundToInt(Last * 0.32f))
					{
						const FVector Plant = (Global[FingerL].GetTranslation() + Global[FingerR].GetTranslation()) * 0.5 - Origin;
						ReferenceGrip = FVector2D(Plant.Y, Plant.Z);
					}
					RecordVaultKey(Index, Last, Travel, Head - FirstHead);
				}
				// Pose Search indexes the original trajectory. Only the legacy Blend Spaces
				// and the collision-clocked hurdle need their root removed at import.
				if (!MatchingClip)
				{
					Local[0] = Manny->GetRefSkeleton().GetRefBonePose()[0];
				}
				for (int32 Bone = 0; Bone < Tracks.Num(); ++Bone)
				{
					FRawAnimSequenceTrack& Track = Tracks[Bone];
					const FTransform& Key = Local[Bone];
					Track.PosKeys.Emplace(Key.GetTranslation());
					Track.RotKeys.Emplace(Key.GetRotation().GetNormalized());
					Track.ScaleKeys.Emplace(Key.GetScale3D());
				}
			}

			UAnimSequence* Output = NewAsset<UAnimSequence>(MatchingClip ? Clip : OutputPath + Input->GetName());
			Output->SetSkeleton(Manny->GetSkeleton());
			Output->SetPreviewMesh(Manny);
			if (MatchingClip)
			{
				Output->bEnableRootMotion = true;
				// Many transitions start metres away from the takeoff origin. Keep the
				// trajectory for the index but leave the moving body at the capsule.
				Output->RootMotionRootLock = ERootMotionRootLock::RefPose;
				// The indexer samples the root track separately from the component pose.
				// Lock that pose as well, or its world-space velocity is counted twice.
				Output->bForceRootLock = true;
				Output->bLoop = Input->bLoop;
			}
			const double Speed = Stride.Speed(Travel, Input->GetPlayLength());
			if (DesiredSpeed > 0.f && Speed > 1.0)
			{
				Output->RateScale = FMath::Clamp(DesiredSpeed / Speed, 0.4, 2.0);
			}
			UE_LOG(LogUWImport, Display, TEXT("%s %.3fs travel=%s speed=%.2f rate=%.2f"),
				*Clip, Input->GetPlayLength(), *Travel.ToCompactString(), Speed, Output->RateScale);
			IAnimationDataController& Controller = Output->GetController();
			Controller.InitializeModel();
			{
				IAnimationDataController::FScopedBracket Bracket(Controller, FText::FromString(TEXT("Retarget investigator motion")), false);
				Controller.SetFrameRate(Rate, false);
				Controller.SetNumberOfFrames(FFrameNumber(Last), false);
				for (int32 Bone = 0; Bone < Tracks.Num(); ++Bone)
				{
					const FName Name = To.BoneNames[Bone];
					const FRawAnimSequenceTrack& Keys = Tracks[Bone];
					if (!Controller.AddBoneCurve(Name, false)
						|| !Controller.SetBoneTrackKeys(Name, Keys.PosKeys, Keys.RotKeys, Keys.ScaleKeys, false))
					{
						UE_LOG(LogUWImport, Error, TEXT("Could not write %s in %s"), *Name.ToString(), *Clip);
						return nullptr;
					}
				}
				Controller.NotifyPopulated();
			}
			if (MatchingClip)
			{
				// Preserve search windows / costs, but never inherit the sample's BranchIn
				// references, gameplay notifies, or links to the source sequence.
				for (const FAnimNotifyEvent& Event : Input->Notifies)
				{
					const auto* State = Cast<UAnimNotifyState_PoseSearchBase>(Event.NotifyStateClass);
					if (!State || State->IsA<UAnimNotifyState_PoseSearchBranchIn>())
					{
						continue;
					}
					FAnimNotifyEvent& Copy = Output->Notifies.AddDefaulted_GetRef();
					Copy.NotifyStateClass = DuplicateObject<UAnimNotifyState>(State, Output);
					Copy.NotifyName = Event.NotifyName;
					Copy.Link(Output, Event.GetTime());
					Copy.EndLink.Link(Output, Event.EndLink.GetTime());
					Copy.SetDuration(Event.GetDuration());
					Copy.TriggerTimeOffset = Event.TriggerTimeOffset;
					Copy.EndTriggerTimeOffset = Event.EndTriggerTimeOffset;
					Copy.Guid = FGuid::NewGuid();
				}
				Output->RefreshCacheData();
			}
			return Save(Output) ? Output : nullptr;
		}

		// 生成调查员的基础移动和翻越动画资源。
		bool Build()
		{
			UAnimSequence* Vault = Import(TEXT("Traversal/Hurdle/M_Neutral_Traversal_Hurdle_1_0_stand_F_V2_Lfoot"), 0.f, true);
			UAnimSequence* Idle = Import(TEXT("Idle/M_Neutral_Stand_Idle_Loop"));
			UAnimSequence* LowIdle = Import(TEXT("Idle/M_Neutral_Crouch_Idle_Loop"));
			if (!Vault || !Idle || !LowIdle)
			{
				return false;
			}

			const auto* Speeds = GetDefault<UUWInvestigatorMotionSet>();
			TArray<UAnimSequence*> Walk, Run, Crouch;
			for (const FString& Direction : TArray<FString>{TEXT("B"), TEXT("BL"), TEXT("LL"), TEXT("FL"),
				TEXT("F"), TEXT("FR"), TEXT("RR"), TEXT("BR")})
			{
				Walk.Add(Import(TEXT("Walk/M_Neutral_Walk_Loop_") + Direction, Speeds->ReferenceWalkSpeed));
				Run.Add(Import(TEXT("Run/M_Neutral_Run_Loop_") + Direction, Speeds->ReferenceSprintSpeed));
				Crouch.Add(Import(TEXT("Crouch/M_Neutral_Crouch_Loop_") + Direction, Speeds->ReferenceCrouchSpeed));
				if (!Walk.Last() || !Run.Last() || !Crouch.Last())
				{
					return false;
				}
			}

			UBlendSpace* Stand = MakeSpace(OutputPath + TEXT("BS_GASP_Standing"), Manny, Idle, Walk, Run);
			UBlendSpace* Low = MakeSpace(OutputPath + TEXT("BS_GASP_Crouching"), Manny, LowIdle, Crouch);
			if (!Stand || !Low || !Save(Stand) || !Save(Low))
			{
				return false;
			}
			// Publish the selection asset last, so a partial import cannot be selected at runtime.
			auto* Motion = NewAsset<UUWInvestigatorMotionSet>(OutputPath + TEXT("DA_GASP_Investigator"));
			Motion->Standing = Stand;
			Motion->Crouching = Low;
			Motion->Vault = Vault;
			Motion->VaultRoot = RootTrack;
			Motion->VaultHead = HeadTrack;
			Motion->VaultWarp = WarpTrack;
			Motion->ReferenceGrip = ReferenceGrip;
			return Motion->IsComplete() && Save(Motion);
		}
	};

	// 构建运动匹配数据库及其选择表。
	bool BuildMatching(FMotionImporter& Importer, const FString& Chooser)
	{
		const FString DataRoot = MatchingPath + TEXT("Search/");
		if (IFileManager::Get().DirectoryExists(*FPackageName::LongPackageNameToFilename(DataRoot)))
		{
			UE_LOG(LogUWImport, Error, TEXT("Incomplete search data. Move LocalGASP/MotionMatching/Search out of Content first."));
			return false;
		}

		TMap<FString, UAnimSequence*> Clips;
		TMap<const UPoseSearchSchema*, UPoseSearchSchema*> Schemas;
		TArray<UPoseSearchDatabase*> Databases;
		auto* Normalization = NewAsset<UPoseSearchNormalizationSet>(DataRoot + TEXT("PSN_Investigator"));
		for (const auto& Group : Groups)
		{
			const FString SourceDB = SourceRoot + TEXT("Animations/MotionMatchingData/Databases/Dense/PSD_Dense_") + Group.Name;
			const auto* Original = Load<UPoseSearchDatabase>(SourceDB);
			if (!Original || !Original->Schema)
			{
				UE_LOG(LogUWImport, Error, TEXT("Missing sample database %s"), *SourceDB);
				return false;
			}
			auto*& Schema = Schemas.FindOrAdd(Original->Schema.Get());
			if (!Schema)
			{
				Schema = RetargetSchema(Original->Schema, Importer.Manny->GetSkeleton(), DataRoot + Original->Schema->GetName());
				if (!Schema)
				{
					UE_LOG(LogUWImport, Error, TEXT("Could not adapt %s"), *Original->Schema->GetName());
					return false;
				}
			}

			auto* Database = NewAsset<UPoseSearchDatabase>(DataRoot + TEXT("PSD_") + Group.Name);
			Database->Schema = Schema;
			Database->PreviewMesh = Importer.Manny;
			ConfigureDatabase(Database, Original);
			Databases.Add(Database);

			for (int32 Id = 0; Id < Original->GetNumAnimationAssets(); ++Id)
			{
				const auto* Entry = Original->GetDatabaseAnimationAsset(Id);
				auto* Source = Cast<UAnimSequence>(Entry->AnimAsset);
				if (!Source || Entry->MirrorOption != EPoseSearchMirrorOption::UnmirroredOnly)
				{
					UE_LOG(LogUWImport, Error, TEXT("Unexpected source entry %s [%d]"), Group.Name, Id);
					return false;
				}
				if (!Entry->IsEnabled() || (Group.Phase == EUWMotionPhase::Fall && !Source->GetName().EndsWith(TEXT("Loop_Fall"))))
				{
					continue;
				}
				const FString Package = MatchingPath + TEXT("Clips/") + Source->GetName();
				UAnimSequence*& Motion = Clips.FindOrAdd(Package);
				if (!Motion)
				{
					Motion = FPackageName::DoesPackageExist(Package) ? Load<UAnimSequence>(Package)
						: Importer.Import(Package, 0.f, false, Source);
				}
				if (!Motion || !Motion->bEnableRootMotion || !Motion->bForceRootLock
					|| Motion->RootMotionRootLock != ERootMotionRootLock::RefPose
					|| Motion->GetSkeleton() != Importer.Manny->GetSkeleton()
					|| Motion->GetNumberOfSampledKeys() != Source->GetNumberOfSampledKeys())
				{
					UE_LOG(LogUWImport, Error, TEXT("Invalid motion %s"), *Package);
					return false;
				}
				FPoseSearchDatabaseAnimationAsset Local;
				Local.AnimAsset = Motion;
				Local.bDisableReselection = Entry->IsDisableReselection();
				Local.SamplingRange = Entry->SamplingRange;
				Database->AddAnimationAsset(Local);
			}
			UE_LOG(LogUWImport, Display, TEXT("Retargeted through %s (%d unique clips)"), Group.Name, Clips.Num());
		}

		// Normalize only against the retargeted set. No source package may be required at play time.
		for (auto* Database : Databases)
		{
			Database->NormalizationSet = Normalization;
			Normalization->Databases.Add(Database);
		}
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (!Save(Normalization))
		{
			return false;
		}
		for (auto* Database : Databases)
		{
			if (!Save(Database) || !VerifyIndex(Database)
				|| (Database->GetName().EndsWith(TEXT("_Loops")) && !HasConsistentVelocity(Database)))
			{
				UE_LOG(LogUWImport, Error, TEXT("Invalid index for %s"), *Database->GetName());
				return false;
			}
			UE_LOG(LogUWImport, Display, TEXT("Indexed %s: %d entries, %d poses, %d dimensions"), *Database->GetName(),
				Database->GetNumAnimationAssets(), Database->GetSearchIndex().GetNumPoses(), Database->Schema->SchemaCardinality);
		}
		return PublishChooser(Chooser, Databases);
	}
}

// 设置动画导入命令的运行环境。
UUWImportGaspCommandlet::UUWImportGaspCommandlet()
{
	IsEditor = true;
	IsClient = false;
	IsServer = false;
	LogToConsole = true;
}

// 解析导入参数并执行动画资源构建。
int32 UUWImportGaspCommandlet::Main(const FString& Params)
{
	using namespace UW::Animation;
	FString Directory;
	if (!FParse::Value(*Params, TEXT("GaspProject="), Directory))
	{
		UE_LOG(LogUWImport, Error, TEXT("Pass -GaspProject=<root of your local UE 5.8 Game Animation Sample>"));
		return 1;
	}
	const FString Content = FPaths::ConvertRelativePathToFull(Directory / TEXT("Content"));
	if (!FPaths::FileExists(Content / TEXT("Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.uasset")))
	{
		UE_LOG(LogUWImport, Error, TEXT("GASP sample character not found in %s"), *Content);
		return 1;
	}
	const FString Existing = OutputPath + TEXT("DA_GASP_Investigator");
	const FString Chooser = MatchingPath + TEXT("CHT_Investigator");
	const bool bHasBase = FPackageName::DoesPackageExist(Existing);
	if (bHasBase)
	{
		const auto* Set = Load<UUWInvestigatorMotionSet>(Existing);
		if (!Set || !Set->IsComplete() || Set->ReferenceGrip.IsZero())
		{
			UE_LOG(LogUWImport, Error, TEXT("Invalid LocalGASP base. No files changed."));
			return 1;
		}
		if (FPackageName::DoesPackageExist(Chooser))
		{
			UE_LOG(LogUWImport, Display, TEXT("Investigator Motion Matching is already installed. Existing local assets unchanged."));
			return 0;
		}
	}
	else if (IFileManager::Get().DirectoryExists(*FPackageName::LongPackageNameToFilename(OutputPath)))
	{
		UE_LOG(LogUWImport, Error, TEXT("LocalGASP is incomplete. Move it out of Content before importing. No files changed."));
		return 1;
	}

	FSampleMount Characters(SourceRoot, Content);
	FSampleMount Rigs(RigRoot, Content);
	FMotionImporter Importer;
	if (!Characters.Mount || !Rigs.Mount || !Importer.Initialize() || (!bHasBase && !Importer.Build())
		|| !BuildMatching(Importer, Chooser))
	{
		UE_LOG(LogUWImport, Error, TEXT("GASP import failed. Verify the source is the UE 5.8 sample."));
		return 1;
	}
	UE_LOG(LogUWImport, Display, TEXT("Created investigator Motion Matching data."));
	return 0;
}
