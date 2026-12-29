#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Surveyor.generated.h"

/** Asks the ground many things at once, for a test to hold to what Unreal's own navigation answers. */
UCLASS()
class ASurveyor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TArray<FVector> Starts;
	UPROPERTY(EditAnywhere) TArray<FVector> Goals;
	UPROPERTY(EditAnywhere) FMatchNavAgent Agent;
	UPROPERTY(EditAnywhere) bool bNoObstacles = false;

	UPROPERTY() TArray<int32> Ways;     // Each an EPathStatus
	UPROPERTY() TArray<FVector> Ends;   // Where each path ends
	UPROPERTY() TArray<float> Lengths;
	UPROPERTY() TArray<FVector> Stops;  // Where each straight walk does
	UPROPERTY() TArray<bool> Blocked;
	UPROPERTY() TArray<FVector> Grounds; // Under a point a meter over each goal
	UPROPERTY() TArray<FVector> Corners; // The last path's

	ON(Spawned) void Survey();
};
