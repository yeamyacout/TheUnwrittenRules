#include "Migrations/UWFeedingLampMigration.h"

#include "Anomalies/Base/UWAnomalyPawn.h"
#include "Anomalies/Data/UWAnomalyDefinition.h"
#include "Anomalies/StreetLamp/Abilities/UWFeedingLampAbility.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace UW::Anomalies
{
	namespace
	{
		constexpr TCHAR LampPath[] = TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Blueprints/BP_FeedingLamp");
		constexpr TCHAR DefinitionPath[] = TEXT("/Game/TheUnwrittenRules/Anomalies/StreetLamp/Data/DA_FeedingLamp");

		// 仅保存本次迁移指定的资源包，不保存当前关卡或其他未提交的编辑。
		bool SaveMigrationAsset(UObject* Asset)
		{
			UPackage* Package = Asset->GetOutermost();
			const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
			if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true))
			{
				return false;
			}
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			return UPackage::SavePackage(Package, Asset, *File, Args);
		}

		// 复制路灯的实际配置，遇到已存在的资产时只复用内容完全一致的版本。
		UUWAnomalyDefinition* FindOrCreateDefinition(const FUWAnomalySetup& Setup)
		{
			if (FPackageName::DoesPackageExist(DefinitionPath))
			{
				const FString ObjectPath = FString(DefinitionPath) + TEXT(".DA_FeedingLamp");
				auto* Existing = LoadObject<UUWAnomalyDefinition>(nullptr, *ObjectPath);
				if (Existing && !Existing->GetOutermost()->IsDirty()
					&& FUWAnomalySetup::StaticStruct()->CompareScriptStruct(&Setup, &Existing->AnomalySetup, 0))
				{
					return Existing;
				}
				UE_LOG(LogTemp, Warning, TEXT("DA_FeedingLamp already exists with different or unsaved data. Skipping migration."));
				return nullptr;
			}
			if (FindPackage(nullptr, DefinitionPath))
			{
				return nullptr;
			}

			UPackage* Package = CreatePackage(DefinitionPath);
			auto* Asset = NewObject<UUWAnomalyDefinition>(Package, TEXT("DA_FeedingLamp"), RF_Public | RF_Standalone | RF_Transactional);
			Asset->AnomalySetup = Setup;
			if (!SaveMigrationAsset(Asset))
			{
				UE_LOG(LogTemp, Error, TEXT("Could not save DA_FeedingLamp. BP_FeedingLamp is unchanged."));
				return nullptr;
			}
			FAssetRegistryModule::AssetCreated(Asset);
			return Asset;
		}
	}

	// 按先保存配置、再绑定蓝图的顺序迁移，已指定数据资产的路灯不会被修改。
	void MigrateFeedingLampDefinition(double /*StartupSeconds*/)
	{
		if (!FPackageName::DoesPackageExist(LampPath))
		{
			return;
		}
		const FString ObjectPath = FString(LampPath) + TEXT(".BP_FeedingLamp");
		auto* Blueprint = LoadObject<UBlueprint>(nullptr, *ObjectPath);
		if (!Blueprint || !Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
		{
			UE_LOG(LogTemp, Warning, TEXT("BP_FeedingLamp is unavailable. Skipping data asset migration."));
			return;
		}
		auto* Defaults = Cast<AUWAnomalyPawn>(Blueprint->GeneratedClass->GetDefaultObject());
		if (!Defaults || Defaults->AnomalyDefinition)
		{
			return;
		}

		const FUWAnomalySetup Original = Defaults->AnomalySetup;
		// 路灯配置被主动清空或依赖未加载时，保留蓝图原状。
		if (!Original.BehaviorTree || !Original.InitialAbilities.ContainsByPredicate(
			// 判断能力列表中是否包含路灯的吞噬能力。
			[](const FUWAbilityGrant& Row) { return Row.Ability && Row.Ability->IsChildOf(UUWFeedingLampAbility::StaticClass()); }))
		{
			return;
		}

		UPackage* LampPackage = Blueprint->GetOutermost();
		const FString File = FPackageName::LongPackageNameToFilename(LampPath, FPackageName::GetAssetPackageExtension());
		const FString BackupDir = FPaths::ProjectSavedDir() / TEXT("Backups/AnomalyMigration");
		const FString Backup = FPaths::CreateTempFilename(*BackupDir, TEXT("BP_FeedingLamp_"), TEXT(".uasset"));
		IFileManager& Files = IFileManager::Get();
		if (LampPackage->IsDirty() || Files.IsReadOnly(*File) || !Files.MakeDirectory(*BackupDir, true)
			|| Files.Copy(*Backup, *File, false) != COPY_OK)
		{
			UE_LOG(LogTemp, Warning, TEXT("BP_FeedingLamp has pending edits, is read-only or cannot be backed up. Skipping migration."));
			return;
		}

		UUWAnomalyDefinition* Definition = FindOrCreateDefinition(Original);
		if (!Definition)
		{
			return;
		}
		Defaults->AnomalyDefinition = Definition;
		Defaults->AnomalySetup = FUWAnomalySetup{};
		LampPackage->MarkPackageDirty();
		if (!SaveMigrationAsset(Blueprint))
		{
			Defaults->AnomalyDefinition = nullptr;
			Defaults->AnomalySetup = Original;
			UE_LOG(LogTemp, Error, TEXT("Could not bind DA_FeedingLamp. Restored the original setup. Backup: %s"), *Backup);
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("Migrated BP_FeedingLamp to %s. Backup: %s"), DefinitionPath, *Backup);
	}
}
