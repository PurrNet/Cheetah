#pragma once

#include "Simulated.h"
#include "Gate.generated.h"

// A call that changes something, wherever it's written: it runs once, in C++'s order
UCLASS()
class AGate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 Age = 0;

	UPROPERTY()
	int32 Shots = 0;

	UPROPERTY()
	TArray<int32> Items;

	UPROPERTY()
	TMap<int32, int32> Scores;

	UPROPERTY()
	TObjectPtr<AGate> Other;

	SIMULATE() void Tick();

	SIMULATE() void Empty();

	SIMULATE() void Lists();

	SIMULATE() void Asks();

	int32 Bump(int32 By);

	void Fire(int32 By);

	void FireAgain(int32 By);

	AGate* Pick(int32 By);
};
