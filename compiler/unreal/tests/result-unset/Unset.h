#pragma once
#include "Simulated.h"

USTRUCT() struct FRaceResult : public FMatchResult { GENERATED_BODY()  UPROPERTY() FPlayerID Winner; };

UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Reads() { if (Match::Result<FRaceResult>().Winner == OwnerId) Match::Finish(); }
};
