#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Streamer.generated.h"

// Loads a level beside the one it is in, and lets it go
UCLASS()
class AStreamer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 LoadsAt = 2;
	UPROPERTY(EditAnywhere) int32 UnloadsAt = 6;
	UPROPERTY() bool bBeside = false;

	SIMULATE() void Wait();
};

// What the streamed level has
UCLASS()
class AStreamed : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Began = -1; // The tick it came into the match at: an Actor that shows it has it
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Post; // One of the level's own beside it, of no simulated class

	ON(Spawned) void Came();
	ON(Destroyed) void Gone();
};
