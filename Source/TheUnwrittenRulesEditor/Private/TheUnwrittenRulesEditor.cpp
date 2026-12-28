#include "Modules/ModuleManager.h"

#include "Anomalies/Components/UWAnomalyComponent.h"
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
		explicit FGrantDetails(FName InClassField) : ClassField(InClassField) {}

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
		virtual void StartupModule() override
		{
			auto& Editor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
			auto Register = [&Editor](UScriptStruct* Row, FName Field)
			{
				Editor.RegisterCustomPropertyTypeLayout(Row->GetFName(),
					FOnGetPropertyTypeCustomizationInstance::CreateLambda([Field]() -> TSharedRef<IPropertyTypeCustomization>
					{
						return MakeShared<FGrantDetails>(Field);
					}));
			};
			Register(FUWAnomalyAbility::StaticStruct(), GET_MEMBER_NAME_CHECKED(FUWAnomalyAbility, Ability));
			Register(FUWAnomalyEffect::StaticStruct(), GET_MEMBER_NAME_CHECKED(FUWAnomalyEffect, Effect));
		}

		virtual void ShutdownModule() override
		{
			if (auto* Editor = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
			{
				Editor->UnregisterCustomPropertyTypeLayout(FUWAnomalyAbility::StaticStruct()->GetFName());
				Editor->UnregisterCustomPropertyTypeLayout(FUWAnomalyEffect::StaticStruct()->GetFName());
			}
		}
	};
}

IMPLEMENT_MODULE(UW::Anomalies::FEditorModule, TheUnwrittenRulesEditor)
