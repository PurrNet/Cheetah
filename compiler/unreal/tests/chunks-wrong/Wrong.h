#pragma once

#include "CoreMinimal.h"
#include "PurrChunkViewer.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchChunk Home;
	UPROPERTY() int32 Hits = 0;
	UPROPERTY() TObjectPtr<UPurrChunkViewerComponent> Viewer;

	ON(ChunkLoading) void Fill(const FChunkLoading& Loading)
	{
		Chunks::Attach(this);
		Chunks::Attach(this, Loading);
		Chunks::Attach(Loading.Chunk, this);
		Loading.Chunk.Size = 10;
		Hits = Loading.Chunk.Corner();
		Home = Loading.Chunk;
	}
	ON(ChunkUnloading) void Empty(const FChunkLoading& Loading) { }
	ON(ChunkLoaded) void Late() { }
	ON(ChunkLoading, Local) UFUNCTION() void Draw(const FChunkLoading& Loading) { }

	SIMULATE() void Run()
	{
		Chunks::SetSize();
		Chunks::SetSize(FVector(1, 1, 1));
		Chunks::Load(Home);
		Hits = Chunks::ChunkAt(GetActorLocation()).Key();
		Viewer->Range = 3;
		Chunks::Attach(Viewer, Home);
	}

	UFUNCTION() void Shown()
	{
		Chunks::SetSize(10);
	}
};
