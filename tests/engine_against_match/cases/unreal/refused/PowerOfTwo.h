#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PowerOfTwo.generated.h"

// The next power of two
UCLASS()
class APowerOfTwo : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Power = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		Power = FMath::RoundUpToPowerOfTwo(Ticks);
	}
};
