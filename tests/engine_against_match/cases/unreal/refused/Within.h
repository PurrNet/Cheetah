#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Within.generated.h"

// Whether a number is in a range
UCLASS()
class AWithin : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() bool bIn = false;
	SIMULATE() void Work()
	{
		Ticks++;
		bIn = FMath::IsWithin(Ticks, 10, 20);
	}
};
