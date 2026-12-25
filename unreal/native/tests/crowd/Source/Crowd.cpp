#include "Crowd.h"

void AWalker::Step()
{
	if (bBeats) Send(FBeat{.Count = Steps});
	if (!bWalks) return;
	Steps++;
	AddActorWorldOffset(FVector(0, 0, 0.5f));
}

void AWalker::Heard(const FBeat& Beat)
{
}

void AGuest::Age()
{
	Life--;
	if (Life <= 0) Destroy();
}

void ACrowd::Walk(FPlayerID Sender, int32 Each)
{
	for (AWalker* One : Match::FindAll<AWalker>())
	{
		const bool bGoes = Each > 0 && One->Number % Each == 0;
		One->bWalks = bGoes;
	}
}

void ACrowd::Beat(FPlayerID Sender, int32 Count)
{
	for (AWalker* One : Match::FindAll<AWalker>())
	{
		const bool bAmong = One->Number < Count;
		One->bBeats = bAmong;
	}
}

void ACrowd::Invite(FPlayerID Sender, bool bOn)
{
	bInvites = bOn;
}

void ACrowd::Bring(FPlayerID Sender, int32 Count)
{
	for (int32 I = 0; I < Count; I++) Match::Spawn<AGuest>(FVector(I * 200, 0, 100));
}

void ACrowd::Lade(FPlayerID Sender)
{
	bLades = true;
}

void ACrowd::Come()
{
	if (bInvites) Match::Spawn<AGuest>(FVector(0, 0, 100));
}
