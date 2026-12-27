#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "UWImportGaspCommandlet.generated.h"

/** Builds local-only Manny locomotion, Pose Search databases and Chooser using the developer's licensed UE 5.8 sample. */
UCLASS()
class UUWImportGaspCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UUWImportGaspCommandlet();
	virtual int32 Main(const FString& Params) override;
};
