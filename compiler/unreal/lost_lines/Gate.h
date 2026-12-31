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

	UPROPERTY()
	FString Name;

	UPROPERTY()
	TArray<int32> Marks;

	SIMULATE() void Tick();

	void Fire(int32 By);

	bool Bump(int32 By);

	virtual int32 Worth() const { return 1; }

	void Sell();
};

// Another that has the methods of the first, some of which are written again for it
UCLASS()
class ABigGate : public AGate
{
	GENERATED_BODY()

public:
	virtual int32 Worth() const override { return 2; }
};
