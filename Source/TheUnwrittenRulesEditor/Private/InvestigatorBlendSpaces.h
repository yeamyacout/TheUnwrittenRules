#pragma once

#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace UW::Animation
{
	// 创建编辑器资产并向资产注册表登记。
	template<class T>
	T* NewAsset(const FString& PackageName)
	{
		UPackage* Package = CreatePackage(*PackageName);
		T* Asset = NewObject<T>(Package, *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
		return Asset;
	}

	// 将编辑后的资产包保存到磁盘。
	inline bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *File, Args);
	}

	// 按方向和步态生成移动混合空间。
	// Rows are idle, walk and (standing only) run. The backward pose closes the angle seam.
	inline UBlendSpace* MakeSpace(const FString& PackageName, USkeletalMesh* Mesh, UAnimSequence* Idle,
		const TArray<UAnimSequence*>& Walk, const TArray<UAnimSequence*>& Run = {})
	{
		if (!Idle || Walk.Num() != 8 || (!Run.IsEmpty() && Run.Num() != 8))
		{
			return nullptr;
		}

		UBlendSpace* Space = NewAsset<UBlendSpace>(PackageName);
		Space->SetSkeleton(Mesh->GetSkeleton());
		Space->SetPreviewMesh(Mesh);
		FStructProperty* Property = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters"));
		if (!Property || Property->ArrayDim < 2)
		{
			return nullptr;
		}
		FBlendParameter* Angle = Property->ContainerPtrToValuePtr<FBlendParameter>(Space, 0);
		Angle->DisplayName = TEXT("Direction");
		Angle->Min = -180.f;
		Angle->Max = 180.f;
		Angle->GridNum = 8;
		Angle->bWrapInput = true;
		FBlendParameter* Gait = Property->ContainerPtrToValuePtr<FBlendParameter>(Space, 1);
		Gait->DisplayName = TEXT("Gait");
		Gait->Min = 0.f;
		Gait->Max = Run.IsEmpty() ? 1.f : 2.f;
		Gait->GridNum = Run.IsEmpty() ? 1 : 2;

		for (int32 Index = 0; Index <= 8; ++Index)
		{
			const float Degrees = -180.f + 45.f * Index;
			if (Space->AddSample(Idle, FVector(Degrees, 0.f, 0.f)) == INDEX_NONE
				|| Space->AddSample(Walk[Index % 8], FVector(Degrees, 1.f, 0.f)) == INDEX_NONE
				|| (!Run.IsEmpty() && Space->AddSample(Run[Index % 8], FVector(Degrees, 2.f, 0.f)) == INDEX_NONE))
			{
				return nullptr;
			}
		}
		Space->ValidateSampleData();
		Space->ResampleData();
		Space->PostEditChange();
		return Space;
	}
}
