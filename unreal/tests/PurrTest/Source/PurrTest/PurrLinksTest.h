#pragma once

#include "Simulated.h"
#include "PurrLinksTest.generated.h"

/** Asks for ways over a level's links once they're there, for a test to hold to what Unreal's own navigation answers. */
UCLASS()
class AWayfinder : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FVector> Starts;
	UPROPERTY() TArray<FVector> Goals;
	UPROPERTY() FMatchNavAgent Agent;
	UPROPERTY() TArray<bool> Ways;
	UPROPERTY() TArray<float> Lengths;

	SIMULATE() void Ask()
	{
		if (Match::Tick() != 5) return;
		for (int32 i = 0; i < Starts.Num(); i++)
		{
			TArray<FVector> Corners;
			Ways.Add(Agent.FindPath(Starts[i], Goals[i], Corners) == EPathStatus::Complete);
			float Length = 0;
			for (int32 k = 1; k < Corners.Num(); k++) Length += FVector::Dist(Corners[k - 1], Corners[k]);
			Lengths.Add(Length);
		}
	}
};
