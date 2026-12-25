#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() FTimerHandle Burning;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<AWrong> Other;
	FTimerHandle Bare;

	SIMULATE() void Lambdas();
	SIMULATE() void Methods();
	SIMULATE() void Handles();
	SIMULATE() void Asks();
	COMMAND(WithOwnership) void Stop(FTimerHandle Which);

	void Burn();
	void Takes(int32 Much);
	bool Gives();
	static void Shared();
};

// Nothing sets a timer of its
UCLASS()
class AQuiet : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FTimerHandle Never;

	SIMULATE() void Step();
};
