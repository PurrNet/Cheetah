#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Least.generated.h"

// The least number there is
UCLASS()
class ALeast : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lowest = MAX_int32;
	UPROPERTY() int32 Highest = MIN_int32;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		const int32 N = (Ticks * 37) % 23;
		Lowest = FMath::Min(Lowest, N);
		Highest = FMath::Max(Highest, N);
	}
};
