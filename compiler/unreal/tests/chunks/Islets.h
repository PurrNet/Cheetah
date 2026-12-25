#pragma once

#include "CoreMinimal.h"
#include "PurrChunkViewer.h"
#include "Simulated.h"
#include "Islets.generated.h"

/** What a chunk has in it: its players alone are shown it. */
UCLASS()
class AIslet : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchChunk Chunk;
	UPROPERTY() FString Named;
};

/** Fills the chunks near the players, and empties them. */
UCLASS()
class AWorldStreamer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Loaded = 0;
	UPROPERTY() int32 Gone = 0;

	ON(EarlySpawned) void Configure();
	ON(ChunkLoading) void Fill(const FChunkLoading& Loading);
	ON(ChunkUnloading) void Empty(const FChunkUnloading& Unloading);
};

/** A player's ship, which the chunks are near. */
UCLASS()
class AShip : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AShip();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrChunkViewerComponent> Viewer;

	ON(PlayerJoined) void Board(FPlayerID Captain) { GiveOwnership(Captain); }
	SIMULATE() void Sail();
};

/** Goes from one chunk to the next, and is shown to the players near the one it's in. */
UCLASS()
class AGull : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FIntVector In;

	SIMULATE() void Fly();
};
