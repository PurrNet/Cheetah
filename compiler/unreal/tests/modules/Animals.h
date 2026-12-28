#pragma once
#include "Modules.h"
#include "Animals.generated.h"

UCLASS()
class ADog : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FCooldown Bark;
	UPROPERTY() TArray<FCooldown> Tricks;
	UPROPERTY() FLeash Leash;
	UPROPERTY() int32 Pulled = 0;
	UPROPERTY() int32 Barks = 0;

	SIMULATE() void Step();
};

UCLASS()
class ACat : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FCooldown Nap;
	UPROPERTY() FLeash Leash;

	SIMULATE() void Step();
};
