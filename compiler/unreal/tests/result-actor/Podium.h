#pragma once
#include "Simulated.h"

class ARacer;
USTRUCT() struct FPlace { GENERATED_BODY()  UPROPERTY() ARacer* Who = nullptr;  UPROPERTY() float Time = 0; };
USTRUCT() struct FRaceResult : public FMatchResult { GENERATED_BODY()  UPROPERTY() FString Track;  UPROPERTY() TArray<FPlace> Podium; };

UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Ends() { Match::Result<FRaceResult>().Podium.Add({this, Match::Time()}); }
};
