#include "UWImportGaspCommandlet.h"

#include "AnimPose.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "InvestigatorBlendSpaces.h"
#include "Misc/Paths.h"
#include "Player/UWInvestigatorAnimInstance.h"
#include "Retargeter/IKRetargetProcessor.h"
#include "Retargeter/IKRetargeter.h"

DEFINE_LOG_CATEGORY_STATIC(LogUWImport, Log, All);

namespace UW::Animation
{
	const FString OutputPath = TEXT("/Game/TheUnwrittenRules/Player/Animations/LocalGASP/");
	const FString SourceRoot = TEXT("/Game/Characters/UEFN_Mannequin/");
	const FString RigRoot = TEXT("/Game/Characters/UE5_Mannequins/");

	// Limit package resolution to the two sample character folders. Never save their packages.
	struct FSampleMount
	{
		TRefCountPtr<UE::PackageName::IMountPoint> Mount;

		FSampleMount(const FString& Root, const FString& ExternalContent)
		{
			Mount = FPackageName::RegisterMountPoint(Root, ExternalContent / Root.RightChop(6));
		}
		~FSampleMount()
		{
			if (Mount)
			{
				FPackageName::UnRegisterMountPoint(Mount);
			}
		}
	};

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

		void Sample(int32 Side, const FVector& Toe, double FramesPerSecond, bool bFirst)
		{
			if (!bFirst && Toe.Z < 5.0 && Previous[Side].Z < 5.0)
			{
				Contacts.Add((Previous[Side] - Toe) * FramesPerSecond);
			}
			Previous[Side] = Toe;
		}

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

		static void AddKey(FRuntimeVectorCurve& Curve, float Phase, const FVector& Value)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Curve.GetRichCurve(Axis)->AddKey(Phase, Value[Axis]);
			}
		}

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

		UAnimSequence* Import(const FString& Clip, float DesiredSpeed = 0.f, bool bVault = false)
		{
			UAnimSequence* Input = Load<UAnimSequence>(SourceRoot + TEXT("Animations/") + Clip);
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
				// CMC and the swept vault path are the only sources of world displacement.
				Local[0] = Manny->GetRefSkeleton().GetRefBonePose()[0];
				for (int32 Bone = 0; Bone < Tracks.Num(); ++Bone)
				{
					FRawAnimSequenceTrack& Track = Tracks[Bone];
					const FTransform& Key = Local[Bone];
					Track.PosKeys.Emplace(Key.GetTranslation());
					Track.RotKeys.Emplace(Key.GetRotation().GetNormalized());
					Track.ScaleKeys.Emplace(Key.GetScale3D());
				}
			}

			UAnimSequence* Output = NewAsset<UAnimSequence>(OutputPath + Input->GetName());
			Output->SetSkeleton(Manny->GetSkeleton());
			Output->SetPreviewMesh(Manny);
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
			return Save(Output) ? Output : nullptr;
		}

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
}

UUWImportGaspCommandlet::UUWImportGaspCommandlet()
{
	IsEditor = true;
	IsClient = false;
	IsServer = false;
	LogToConsole = true;
}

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
	const FString OutputDir = FPackageName::LongPackageNameToFilename(OutputPath);
	if (IFileManager::Get().DirectoryExists(*OutputDir))
	{
		const FString Existing = OutputPath + TEXT("DA_GASP_Investigator");
		const auto* Set = FPackageName::DoesPackageExist(Existing) ? Load<UUWInvestigatorMotionSet>(Existing) : nullptr;
		if (Set && Set->IsComplete() && !Set->ReferenceGrip.IsZero())
		{
			UE_LOG(LogUWImport, Display, TEXT("Investigator motion set already installed. Existing local assets unchanged."));
			return 0;
		}
		UE_LOG(LogUWImport, Error, TEXT("LocalGASP is incomplete. Move it out of Content before importing. No files changed."));
		return 1;
	}
	FSampleMount Characters(SourceRoot, Content);
	FSampleMount Rigs(RigRoot, Content);
	FMotionImporter Importer;
	if (!Characters.Mount || !Rigs.Mount || !Importer.Initialize() || !Importer.Build())
	{
		UE_LOG(LogUWImport, Error, TEXT("GASP import failed. Verify the source is the UE 5.8 sample."));
		return 1;
	}
	UE_LOG(LogUWImport, Display, TEXT("Created investigator motion set, two Blend Spaces and 27 local animations."));
	return 0;
}
