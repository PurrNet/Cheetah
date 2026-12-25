#pragma once
#include "Simulated.h"

USTRUCT() struct FKept { GENERATED_BODY()  UPROPERTY() FPlayerID Player; };
USTRUCT() struct FRaceResult : public FMatchResult { GENERATED_BODY()  UPROPERTY() FPlayerID Winner; };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Sets()
	{
		Match::Result().Winner = OwnerId;
		Match::Result<FKept>().Player = OwnerId;
		Match::Result<FRaceResult>(1).Winner = OwnerId;
		Match::Result<FRaceResult>().Loser = OwnerId;
		Match::Result<FRaceResult>().Winner = OwnerId;
		Match::EndMatch();
	}
};
