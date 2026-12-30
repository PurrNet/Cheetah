#pragma once

#include "Components/BoxComponent.h"
#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "Simulated.h"
#include "Sluice.generated.h"

/** Nothing of this match meets anything, and its components stay where they are: they only cut the ground. */
UCLASS()
class ASluice : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() UBoxComponent* Gate;
	UPROPERTY() bool bOpen = false;
	UPROPERTY() bool bWas = false;

	SIMULATE() void Work()
	{
		TArray<FVector> Corners;
		const bool bWay = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners) == EPathStatus::Complete;
		if (bWay != bWas) UE_LOG(LogTemp, Display, TEXT("%s"), bWay ? TEXT("there") : TEXT("no way"));
		if (bWay != bWas && IsValid(Gate)) Gate->bDynamicObstacle = bOpen = !bOpen;
		bWas = bWay;
	}
};
