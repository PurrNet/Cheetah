#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "AsksPlaces.generated.h"

// Asks where any Actor is on what it's attached to, for which the match has where the level's other Actors stand that one is on. No
// scene of the cases has it: each plays with it in the match as it does without it (hosts/unreal.mjs, --beside)
UCLASS()
class AAsksPlaces : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ASimulatedActor> One;
	UPROPERTY() FVector At = FVector(0, 0, 0);

	SIMULATE() void Asks()
	{
		if (One) At = One->GetRootComponent()->GetRelativeLocation();
	}
};
