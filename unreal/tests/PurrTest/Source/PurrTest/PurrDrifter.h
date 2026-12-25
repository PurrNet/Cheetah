#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrDrifter.generated.h"

/** What shared_play.mjs saves with another rule while it plays in two editors. */
UCLASS()
class ADrifter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Rule = 0;
	UPROPERTY() int32 Ticks = 0;

	UPROPERTY() int32 Pace = 0;

	SIMULATE() void Drift();
	SIMULATE() void Hurry();
};
