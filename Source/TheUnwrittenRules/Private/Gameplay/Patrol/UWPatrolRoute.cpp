#include "Gameplay/Patrol/UWPatrolRoute.h"

#include "Components/SplineComponent.h"

// 在编辑器中通过样条控制点编辑巡逻路线。
AUWPatrolRoute::AUWPatrolRoute()
{
	Route = CreateDefaultSubobject<USplineComponent>(TEXT("Route"));
	SetRootComponent(Route);
	Route->SetClosedLoop(false);
	Route->SetLocationAtSplinePoint(1, FVector(650, 0, 0), ESplineCoordinateSpace::Local);
	Route->SetHiddenInGame(true);
	Route->SetCanEverAffectNavigation(false);
}

// 仅将样条控制点作为目的地，两点之间由导航网格负责绕障。
bool AUWPatrolRoute::NextStop(int32& Cursor, FVector& Stop) const
{
	const int32 Count = Route->GetNumberOfSplinePoints();
	if (Count <= 0)
	{
		return false;
	}
	const int32 Period = Route->IsClosedLoop() || Count == 1 ? Count : 2 * (Count - 1);
	Cursor %= Period;
	const int32 Index = Cursor < Count ? Cursor : Period - Cursor;
	Stop = Route->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::World);
	Cursor = (Cursor + 1) % Period;
	return true;
}
