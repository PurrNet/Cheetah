// What a player's machine predicts where SHOULD_PREDICT() and a Blueprint's Should Predict say it: PurrFiltersTest.cpp
#pragma once

#include "Simulated.h"
#include "PurrFiltersTest.generated.h"

class UPurrMatch;

// Its ticks say how far a machine has it: one that isn't predicted has fewer than one that is
UCLASS()
class ATracker : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Test") FPlayerID Target;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Count() { Ticks++; }
	COMMAND(WithSender) void Chase(FPlayerID Sender, bool bThem) { Target = bThem ? Sender : FPlayerID(); }
};

UCLASS()
class AStalker : public ATracker
{
	GENERATED_BODY()

public:
	SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const { return Target == Player; }
};

/** One with no filter, two with C++'s, and one with a Blueprint's. Nobody is anyone's target at first. */
struct FTrackers
{
	ATracker* Free;
	AStalker* Mine;
	AStalker* Other;
	ATracker* Drawn;
};
FTrackers PutTrackers(UWorld* World);
// What the one who joined predicts of them, and what the one who hosts has
void CheckFilters(UPurrMatch* Match, const FTrackers& Has);
void CheckFiltered(const FTrackers& Has);
