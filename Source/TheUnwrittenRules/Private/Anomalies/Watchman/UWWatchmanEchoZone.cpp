#include "Anomalies/Watchman/UWWatchmanEchoZone.h"

#include "Components/BoxComponent.h"

// 设置只与角色重叠的回声区域，运行时不显示边框。
AUWWatchmanEchoZone::AUWWatchmanEchoZone()
{
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("EchoVolume"));
	SetRootComponent(Bounds);
	Bounds->InitBoxExtent(FVector(520.f, 300.f, 240.f));
	Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Bounds->SetCollisionObjectType(ECC_WorldDynamic);
	Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	Bounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Bounds->SetGenerateOverlapEvents(true);
	Bounds->SetCanEverAffectNavigation(false);
	Bounds->SetHiddenInGame(true);
	Bounds->ShapeColor = FColor(50, 186, 205);
}
