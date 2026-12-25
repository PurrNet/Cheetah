#include "Crates.h"

ABarrel::ABarrel()
{
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

FMatchTask ACrate::Rot(int32 By)
{
	co_await Match::NextTick();
	Hp -= By;
	UE_LOG(LogTemp, Display, TEXT("rots to %d at %d"), Hp, Match::Tick());
}

FMatchTask ACrate::Settle()
{
	co_await Match::NextTick();
	Wear(1);
	UE_LOG(LogTemp, Display, TEXT("settles at %d, %d"), Hp, Match::Tick());
}

FMatchTask AChest::Rot(int32 By)
{
	co_await Super::Rot(By);
	Gold++;
	UE_LOG(LogTemp, Display, TEXT("...and has %d gold"), Gold);
}

FMatchTask AMover::Run()
{
	co_await Crate->Rot(2);
	UE_LOG(LogTemp, Display, TEXT("rotted by %d"), Match::Tick());
	Rotting = Crate->Rot(1);
	co_await Crate->Settle();
	co_await Rotting;
	co_await Pick()->Settle();
	UE_LOG(LogTemp, Display, TEXT("done at %d"), Match::Tick());
}

void AMover::Go()
{
	if (Match::Tick() == 2)
	{
		X = Crate->Wear(1);
		Crate->Wear(2);
		X += Crate->Wear(1) + Crate->Size(1) * 1000;
		Pick()->Wear(Pick()->Wear_any(3));
		UE_LOG(LogTemp, Display, TEXT("x %d, hp %d, %d"), X, Crate->Hp, Pick()->Sort(5, true));
		Run();
	}
	if (Match::Tick() == 12) UE_LOG(LogTemp, Display, TEXT("stood %d"), Crate->Steps);
}
