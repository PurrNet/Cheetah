#include "Islets.h"

AShip::AShip()
{
	Viewer = CreateDefaultSubobject<UPurrChunkViewerComponent>(TEXT("Viewer"));
	Viewer->Radius = FIntVector(1, 1, 0);
}

void AWorldStreamer::Configure()
{
	UE_LOG(LogTemp, Display, TEXT("chunks of %.0f, kept %d"), Chunks::Size(), Chunks::Linger());
	Chunks::SetSize(1000);
	Chunks::SetLinger(5);
}

void AWorldStreamer::Fill(const FChunkLoading& Loading)
{
	Loaded++;
	AIslet* Islet = Match::Spawn<AIslet>(Loading.Chunk.Center());
	Islet->Chunk = Loading.Chunk;
	Islet->Named = Loading.Chunk.Key();
	Chunks::Attach(Islet, Loading.Chunk);
	if (Loading.Chunk.At == FIntVector(0, 0, 0))
	{
		Chunks::Attach(Match::Spawn<AGull>(Loading.Chunk.Center()), Loading.Chunk);
		UE_LOG(LogTemp, Display, TEXT("the first is %s, at %s, %.0f a side"), *Loading.Chunk.Key(), *Loading.Chunk.Center().ToString(), Loading.Chunk.Size);
		for (AShip* Ship : Match::FindAll<AShip>()) UE_LOG(LogTemp, Display, TEXT("its captain has it: %d"), Loading.Chunk.Audience.Contains(Ship->OwnerId));
	}
}

void AWorldStreamer::Empty(const FChunkUnloading& Unloading)
{
	Gone++;
	for (AIslet* Islet : Match::FindAll<AIslet>())
	{
		if (Islet->Chunk.At == Unloading.Chunk.At && Islet->Chunk.Dimension == Unloading.Chunk.Dimension) Islet->Destroy();
	}
}

void AShip::Sail()
{
	if (Match::Tick() == 3 || Match::Tick() == 40)
	{
		int32 Islets = 0;
		FString Named;
		for (AIslet* Islet : Match::FindAll<AIslet>())
		{
			Islets++;
			if (Islet->Chunk.At.X == 2) Named = Islet->Named;
		}
		UE_LOG(LogTemp, Display, TEXT("%d islets, %s"), Islets, *Named);
	}
	if (Match::Tick() == 10) SetActorLocation(FVector(1500, 500, 0)); // A column on
	if (Match::Tick() == 50) Viewer->Dimension = 1;
	if (Match::Tick() == 60) Viewer->Radius.X = 0;
	if (Match::Tick() == 70)
	{
		for (AWorldStreamer* Streamer : Match::FindAll<AWorldStreamer>()) UE_LOG(LogTemp, Display, TEXT("%d came and %d went"), Streamer->Loaded, Streamer->Gone);
	}
}

void AGull::Fly()
{
	AddActorWorldOffset(FVector(40, 0, 0));
	const FIntVector Now = Chunks::ChunkAt(GetActorLocation());
	if (Now == In) return;
	for (AIslet* Islet : Match::FindAll<AIslet>())
	{
		if (Islet->Chunk.At != Now || Islet->Chunk.Dimension != 0) continue;
		Chunks::Attach(this, Islet->Chunk);
		In = Now;
		UE_LOG(LogTemp, Display, TEXT("the gull is in %s at %d"), *Now.ToString(), Match::Tick());
	}
}
