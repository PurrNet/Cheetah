#pragma once
#include "Simulated.h"

USTRUCT() struct FRaceResult : public FMatchResult { GENERATED_BODY()  UPROPERTY() FPlayerID Winner; };
USTRUCT() struct FScores : public FMatchResult { GENERATED_BODY()  UPROPERTY() int32 Best = 0; };
USTRUCT() struct FCupResult : public FRaceResult { GENERATED_BODY()  UPROPERTY() int32 Cup = 0; };
