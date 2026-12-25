#include "Door.h"

// Entry is the engine's own, in every project, so the editor's tests can open it
void ADoor::Wait()
{
	if (Match::Tick() == OpensAt) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));
}

void ADoor::Came()
{
	Began = Match::Tick();
}

void ADoor::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("the door goes with its level at %d"), Match::Tick());
}

void ADoor::Restart(FPlayerID Sender)
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AKeeper::Came()
{
	Match::Keep(this);
}

void AKeeper::Count()
{
	Kept++;
	Since = Match::TimeSinceLevelLoad();
	const bool bThere = UGameplayStatics::GetCurrentLevelName(this) == TEXT("Entry");
	if (Match::Tick() == 2 || Match::Tick() == 6) UE_LOG(LogTemp, Display, TEXT("in %s%s, for %.3f s"), *UGameplayStatics::GetCurrentLevelName(this), bThere ? TEXT(" now") : TEXT(""), Since);
	if (Match::Tick() == 6) UE_LOG(LogTemp, Display, TEXT("the keeper is still here at %d"), Match::Tick());
}

void AKeeper::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("the keeper goes with its level at %d"), Match::Tick());
}

// The same level, named so, is the same scene of the match
void ADoor::Out(FPlayerID Sender)
{
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Engine/Maps/Entry")));
}
