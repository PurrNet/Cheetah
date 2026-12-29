#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FVector> Corners;
	UPROPERTY() FMatchNavAgent Big;
	UPROPERTY() FVector Ground;
	UPROPERTY() int32 Hits = 0;

	SIMULATE() void Run()
	{
		FMatchNavigation::FindPath(FVector(0, 0, 0), Corners);
		FMatchNavigation::FindPath(FVector(0, 0, 0), FVector(1, 1, 1), Ground);
		FMatchNavigation::FindNearest(FVector(0, 0, 0), Ground);
		FMatchNavigation::For(3).FindPath(FVector(0, 0, 0), FVector(1, 1, 1), Corners);
		FMatchNavigation::For(TEXT("Large"), TEXT("Small"));
		FMatchNavAgent::Nearest(FVector(0, 0, 0), Ground);
		Big.For(TEXT("Large"));
		Hits = FMatchNavigation::MaskOf(Hits);
		Hits = FMatchNavigation::MaskOf(UNavArea_Obstacle());
		Hits = FMatchNavigation::MaskOf();
	}
};
