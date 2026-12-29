#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Lookout.generated.h"

/** Asks the level's ground through functions any code may call, in a level with none: each is told of as nobody's own. */
UCLASS()
class ALookout : public ASimulatedActor
{
	GENERATED_BODY()
public:
	static bool Reaches(const FVector& From, const FVector& To);

	ON(Spawned) void Look();
};
