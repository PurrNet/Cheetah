#include "Streamer.h"

// Rooms is saved by the editor's tests before they build anything (PurrBridgeCommandlet.cpp), with one AStreamed
void AStreamer::Wait()
{
	const int32 Tick = Match::Tick();
	if (Tick == LoadsAt || Tick == LoadsAt + 1) // The second does nothing: a level is loaded once
	{
		UGameplayStatics::LoadStreamLevel(this, TEXT("/Game/PurrLevels/Rooms"), true, false, FLatentActionInfo());
	}
	if (Tick == UnloadsAt)
	{
		UGameplayStatics::UnloadStreamLevel(this, FName(TEXT("/Game/PurrLevels/Rooms")), FLatentActionInfo(), false);
	}
	const bool bHas = UGameplayStatics::GetStreamingLevel(this, TEXT("Rooms"))->IsLevelLoaded();
	if (bHas != bBeside) UE_LOG(LogTemp, Display, TEXT("beside it from %d: %d, in %s for %.2f s"), Tick, bHas, *UGameplayStatics::GetCurrentLevelName(this), Match::TimeSinceLevelLoad());
	bBeside = bHas;
}

void AStreamed::Came()
{
	Began = Match::Tick();
	if (Post) Post->AddActorWorldOffset(FVector(0, 0, 100));
	UE_LOG(LogTemp, Display, TEXT("the streamed level's Actor comes at %d"), Match::Tick());
}

void AStreamed::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("the streamed level's Actor goes at %d"), Match::Tick());
}
