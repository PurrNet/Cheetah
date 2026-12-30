#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Unsigned.generated.h"

// A hash in unsigned numbers, which go over their end as they should
UCLASS()
class AUnsigned : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Hashed = 17;
	SIMULATE() void Work()
	{
		Ticks++;
		Hashed = int32(uint32(Hashed) * 31u + uint32(Ticks));
	}
};
