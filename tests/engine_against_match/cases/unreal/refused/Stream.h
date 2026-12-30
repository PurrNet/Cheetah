#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Simulated.h"
#include "Stream.generated.h"

// A random stream of a seed, which gives the same numbers in Unreal each time
UCLASS()
class AStream : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FRandomStream Dice = FRandomStream(1234);
	UPROPERTY() int32 Die = 0;
	UPROPERTY() float Part = 0;
	SIMULATE() void Work()
	{
		Die = Dice.RandRange(1, 6);
		Part = Dice.FRand() * 100;
	}
};
