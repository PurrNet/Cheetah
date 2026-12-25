#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Yard.generated.h"

// What the Schedule window, the Profiler and the hints call each method, and where it is (expected.schedule)

USTRUCT()
struct FStruck : public FMatchEvent { GENERATED_BODY() UPROPERTY() int32 By = 0; };

UCLASS()
class AMark : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Total = 0;
	UPROPERTY() TArray<int32> Hits;

	ON(Struck) void Take(const FStruck& Struck);
};

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() AMark* Mark = nullptr;
	UPROPERTY() float Turn = 0;

	SIMULATE() void Work();
	SIMULATE() void Spin();
	ON(Spawned) void Rise();
	COMMAND(WithOwnership) void Load(int32 Shots);

private:
	void Strike(int32 By);
};
