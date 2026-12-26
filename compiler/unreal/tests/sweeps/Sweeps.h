// Match::ActorSweep and ActorSweepMulti: what an Actor's own collision would stop at
#pragma once

#include "Simulated.h"
#include "Sweeps.generated.h"

class UBoxComponent;
class UPurrBodyComponent;

UCLASS()
class ASwept : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() UBoxComponent* Box;
	UPROPERTY() UPurrBodyComponent* Body;
	UPROPERTY() int32 Number = 0;
};

UCLASS()
class ASweeper : public ASwept
{
	GENERATED_BODY()

public:
	SIMULATE() void Think();
};
