#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "RoundsUp.generated.h"

// How many tables of seven so many sit at
UCLASS()
class ARoundsUp : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Tables = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		Tables = FMath::DivideAndRoundUp(Ticks, 7);
	}
};
