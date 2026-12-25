#include "Gate.h"

void AGate::Open()
{
	UGameplayStatics::OpenLevel(this, FName(*Next));
	UGameplayStatics::OpenLevel(this);
	UGameplayStatics::LoadStreamLevel(this, FName(*Next), true, false, FLatentActionInfo());
	UGameplayStatics::UnloadStreamLevel(this, FName(*Next), FLatentActionInfo(), false);
	if (UGameplayStatics::GetStreamingLevel(this, FName(*Next))->IsLevelLoaded()) return;
	if (UGameplayStatics::GetStreamingLevel(this, TEXT("Rooms"))->IsLevelVisible()) return;
}
