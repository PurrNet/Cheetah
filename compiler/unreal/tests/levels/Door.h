#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Door.generated.h"

// Opens the next level, and the level it is in again
UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 OpensAt = 3;
	UPROPERTY() int32 Began = -1; // The tick it came into the match at

	ON(Spawned) void Came();

	SIMULATE() void Wait();
	ON(Destroyed) void Gone();
	COMMAND(WithSender) void Restart(FPlayerID Sender);
	COMMAND(WithSender) void Out(FPlayerID Sender);
};

// Stays in the match when a level opens (Match::Keep)
UCLASS()
class AKeeper : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Kept = 0; // How many ticks it has been in the match

	UPROPERTY() float Since = 0;

	ON(Spawned) void Came();
	SIMULATE() void Count();
	ON(Destroyed) void Gone();
};
