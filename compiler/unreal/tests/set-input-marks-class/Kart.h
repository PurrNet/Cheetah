#pragma once
#include "Simulated.h"

USTRUCT()
struct FSteer : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(meta = (Absolute)) float Wheel = 0;
};

// Only the input says what a late player's guessed input does with a field
UCLASS()
class AKart : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(meta = (Absolute)) float Lap = 0;
	UPROPERTY(meta = (Accumulate)) float Fuel = 0;
	UPROPERTY() float Speed = 0;
	SIMULATE() void Drive(const FSteer& In) { Speed = In.Wheel + Lap; }
};
