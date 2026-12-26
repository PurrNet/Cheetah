#pragma once

#include "Kismet/KismetMathLibrary.h"
#include "Simulated.h"
#include "Roulette.generated.h"

using K = UKismetMathLibrary;

UCLASS()
class ARoulette : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float Turn = 0;

	SIMULATE() void Spin()
	{
		Turn = K::RandomFloatInRange(0, 360);
		Turn += K::RandomInteger(5);
		Turn += UKismetMathLibrary::RandomBool() ? 1 : 0;
		Turn = K::Percent_FloatFloat(Turn, 360);
		Turn = K::PerlinNoise1D(Turn);
		Turn += GetTypeHash(FString(TEXT("a")));
	}
};
