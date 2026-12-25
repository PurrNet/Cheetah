#include "Cards.h"

void ASeat::Play()
{
	if (Match::Tick() == 6)
	{
		Visibility::Reset<UNotes>(this);
		Visibility::Set(this, FAudience::Only(OwnerId));
	}
	if (Match::Tick() == 7) Visibility::Set(this, FAudience::All());
	if (Match::Tick() == 9) UE_LOG(LogTemp, Display, TEXT("the seat has %d cards still, which the server always knows"), Hand->Cards.Num());
}

void ADealer::Run()
{
	if (Match::Tick() == 3)
	{
		Clue = Match::Spawn<AClue>(FVector::ZeroVector);
		Clue->Number = 5;
		Share(Clue, Clues);
	}
	if (Match::Tick() == 4)
	{
		const FPlayerID Friend = Other->OwnerId;
		const TArray<FPlayerID> Known = {Seat->OwnerId, Friend};
		FAudience Told = FAudience::Only(Seat->OwnerId);
		Told.Add(Friend);
		Told.Remove(Seat->OwnerId);
		if (Told != Finders && Told.Contains(Friend) && !Told.Contains(Seat->OwnerId)) UE_LOG(LogTemp, Display, TEXT("told the friend alone"));
		Visibility::Set(Clues, Told);
		Visibility::Set<UHand>(Seat, Clues);
		Finders = Everyone(Known);
	}
	if (Match::Tick() == 8)
	{
		if (Finders.Contains(Other->OwnerId)) UE_LOG(LogTemp, Display, TEXT("the friend too"));
		FAudience Nobody;
		if (Nobody == FAudience::None()) UE_LOG(LogTemp, Display, TEXT("and by itself nobody"));
		Visibility::DestroyGroup(Clues);
		Clues = FVisibilityGroup();
		Clue->Destroy();
	}
}

void ASeat::Appear() { SetActorHiddenInGame(false); }
void ASeat::Vanish() { SetActorHiddenInGame(true); }
void ASeat::VanishMine() { }
