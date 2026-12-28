#include "Modules/ModuleManager.h"

#include "Editor.h"
#include "Migrations/UWFeedingLampMigration.h"
#include "Misc/App.h"

#include "GAS/Types/UWAbilityGrant.h"
#include "GAS/Types/UWEffectGrant.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "IPropertyTypeCustomization.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"

namespace UW::Anomalies
{
	/** Keep the class picker visible even when the ability/effect row is collapsed. */
	class FGrantDetails final : public IPropertyTypeCustomization
	{
	public:
		// 记录当前配置行中用于选择类的字段名。
		explicit FGrantDetails(FName InClassField) : ClassField(InClassField) {}

		// 在折叠行的标题栏中显示能力或效果的类选择器。
		virtual void CustomizeHeader(TSharedRef<IPropertyHandle> Row, FDetailWidgetRow& Header,
			IPropertyTypeCustomizationUtils& Utils) override
		{
			const TSharedPtr<IPropertyHandle> Class = Row->GetChildHandle(ClassField);
			if (Class.IsValid())
			{
				Header.NameContent()[Row->CreatePropertyNameWidget()]
					.ValueContent().MinDesiredWidth(260.f)[Class->CreatePropertyValueWidget()];
			}
		}

		// 在展开的配置行中显示类选择器以外的字段。
		virtual void CustomizeChildren(TSharedRef<IPropertyHandle> Row, IDetailChildrenBuilder& Children,
			IPropertyTypeCustomizationUtils& Utils) override
		{
			uint32 Count = 0;
			Row->GetNumChildren(Count);
			for (uint32 Index = 0; Index < Count; ++Index)
			{
				const auto Field = Row->GetChildHandle(Index);
				if (Field.IsValid() && Field->GetProperty() && Field->GetProperty()->GetFName() != ClassField)
				{
					Children.AddProperty(Field.ToSharedRef());
				}
			}
		}

	private:
		FName ClassField;
	};

	class FEditorModule final : public IModuleInterface
	{
	public:
		// 注册能力和效果的详情面板布局及路灯配置迁移回调。
		virtual void StartupModule() override
		{
			auto& Editor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
			// 注册指定结构体的自定义属性布局。
			auto Register = [&Editor](UScriptStruct* Row, FName Field)
			{
				Editor.RegisterCustomPropertyTypeLayout(Row->GetFName(),
					// 为当前字段创建详情面板布局实例。
					FOnGetPropertyTypeCustomizationInstance::CreateLambda([Field]() -> TSharedRef<IPropertyTypeCustomization>
					{
						return MakeShared<FGrantDetails>(Field);
					}));
			};
			Register(FUWAbilityGrant::StaticStruct(), GET_MEMBER_NAME_CHECKED(FUWAbilityGrant, Ability));
			Register(FUWEffectGrant::StaticStruct(), GET_MEMBER_NAME_CHECKED(FUWEffectGrant, Effect));

			if (GIsEditor && !IsRunningCommandlet() && !IsRunningGame() && !FApp::IsUnattended())
			{
				MigrationHandle = FEditorDelegates::OnEditorInitialized.AddStatic(&MigrateFeedingLampDefinition);
			}
		}

		// 移除迁移回调并注销自定义布局。
		virtual void ShutdownModule() override
		{
			FEditorDelegates::OnEditorInitialized.Remove(MigrationHandle);
			if (auto* Editor = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
			{
				Editor->UnregisterCustomPropertyTypeLayout(FUWAbilityGrant::StaticStruct()->GetFName());
				Editor->UnregisterCustomPropertyTypeLayout(FUWEffectGrant::StaticStruct()->GetFName());
			}
		}

	private:
		FDelegateHandle MigrationHandle;
	};
}

IMPLEMENT_MODULE(UW::Anomalies::FEditorModule, TheUnwrittenRulesEditor)
