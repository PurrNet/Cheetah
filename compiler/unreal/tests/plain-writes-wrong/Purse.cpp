#include "Purse.h"

APurse::APurse()
{
	Gold = 3;
	Start(2);
}

void APurse::Earn() { Take(1); }
void APurse::Buy(int32 Coin) { Gold -= Coin; }

void APurse::Take(int32 Coin)
{
	Gold += Coin;
	Coins.Add(Coin);
}

// Each line of these that says so does nothing
void APurse::Spend(int32 Coin)
{
	Gold -= Coin;
	Coins.Remove(Coin);
}

void APurse::Give(APurse* To, int32 Coin)
{
	To->Coins.Add(Coin);
	To->Take(Coin);
}

void APurse::Throw()
{
	SetActorLocation(FVector(0, 0, 1));
	Destroy();
}

void APurse::Rob(APurse* Of) { Of->Gold = 0; }

void APurse::EndPlay(const EEndPlayReason::Type Reason)
{
	Other->Gold += Gold;
	Super::EndPlay(Reason);
}

void APurse::Landed(const FHitResult& Hit) { Gold--; }

// None of these does
void APurse::Glow(float By)
{
	Shine += By;
	int32 Gold = 2;
	Gold += 1;
	Shown = Gold + Worth();
}

void APurse::Ask() { SendCommand<&APurse::Buy>(1); }
void APurse::Fill() { Coins.Add(1); }
void APurse::Start(int32 Coin) { Coins.Add(Coin); }

void APurse::OnConstruction(const FTransform& Transform)
{
	Gold = 5;
	Fill();
}

void APurse::Sort() { Coins.Sort(); }
