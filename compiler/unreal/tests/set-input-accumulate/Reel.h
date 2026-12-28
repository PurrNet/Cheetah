#pragma once
#include "Simulated.h"

// An Accumulate field's default is what a tick with nothing new has: zero
USTRUCT()
struct FReel : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(meta = (Accumulate)) float Turn = 1;
	UPROPERTY(meta = (Accumulate)) bool bTap = false;
};

UCLASS()
class ARod : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Line = 0;
	SIMULATE() void Wind(const FReel& In) { if (In.bTap) Line += In.Turn; }
};
