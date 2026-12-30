#pragma once

#include "Simulated.h"
#include "Gate.generated.h"

UCLASS()
class AGate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 Open = 0;

	UPROPERTY()
	int32 Shots = 0;

	UPROPERTY()
	float Speed = 0;

	SIMULATE() void Tick();

	void Fire(int32 By);

	bool Bump(int32 By);
};
