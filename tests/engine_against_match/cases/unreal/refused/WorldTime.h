#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "WorldTime.generated.h"

// The time as the world has it
UCLASS()
class AWorldTime : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Now = 0;
	UPROPERTY() float Delta = 0;
	SIMULATE() void Go()
	{
		Now = GetWorld()->GetTimeSeconds() * 100;
		Delta = GetWorld()->GetDeltaSeconds() * 1000;
	}
};
