#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Doubles.generated.h"

// Numbers a float can't hold
UCLASS()
class ADoubles : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() double Large = 100000000;
	UPROPERTY() double Tenth = 0;
	UPROPERTY() int32 Units = 0;
	UPROPERTY() int32 Tenths = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		Large += 1;
		Tenth += 0.1;
		Units = int32(Large - 100000000.0);
		Tenths = int32(Tenth * 1000000.0);
	}
};

// ...and of a vector, whose parts are doubles in Unreal
UCLASS()
class AFarVector : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Far = FVector(10000000, 0, 0);
	UPROPERTY() int32 Units = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		Far += FVector(0.25, 0, 0);
		Units = FMath::RoundToInt32((Far.X - 10000000.0) * 4);
	}
};
