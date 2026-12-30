#include "Duelist.h"

ADuelist::ADuelist()
{
	Player = CreateDefaultSubobject<UDuelPlayer>(TEXT("Player"));
	Spin = CreateDefaultSubobject<USpin>(TEXT("Spin"));
	Pawn = CreateDefaultSubobject<UPurrPawn>(TEXT("Pawn"));
}

void UTank::Load()
{
	health = 60;
	stats.armor = 1;
}

void UTank::Fire()
{
	if (Shells > 0 && Duel::Hurt(this, 5) < 1000) Shells--;
}

void UTank::Struck(int32 Was)
{
	UE_LOG(LogTemp, Display, TEXT("a tank from %d to %d, %d shells"), Was, health, Shells);
}

void ADuelist::Fight()
{
	Ticks++;
	if (!Rival) return;
	if (Ticks == 1)
	{
		Player->target = Rival;
		Player->stats.armor++;
		Rival->Player->stats = Player->stats;
		Rival->Player->hits.Add(1);
		Rival->Pawn->worth += Pawn->worth;
		UE_LOG(LogTemp, Display, TEXT("a pawn worth %d"), Rival->Pawn->worth);
	}
	if (Ticks == 2)
	{
		const int32 Left = Duel::Hurt(Player, 10);
		Duel::Hurt(Rival->Player, Left);
		UDuelPlayer* Theirs = Player->target->FindComponentByClass<UDuelPlayer>();
		UE_LOG(LogTemp, Display, TEXT("%d left, %d of theirs, worth %d and %d"), Left, Theirs->health, Duel::Worth(Player), UDuelFunctions::Worth(Theirs, 1));
	}
	if (Ticks == 3)
	{
		Duel::Trade(Player, Rival->Player);
		UE_LOG(LogTemp, Display, TEXT("%d and %d after a trade, %f turned"), Player->health, Rival->Player->health, Duel::Turned(Rival->Spin, Player));
		ADuelist* Third = Match::Spawn<ADuelist>(FVector(5, 0, 0));
		Third->Player->health = 7;
		Third->Spin->speed = 100;
		UE_LOG(LogTemp, Display, TEXT("a third with %d, worth %d"), Duel::Hurt(Third->Player, 4), Duel::Worth(Third->Player));
	}
	if (Ticks == 4)
	{
		const FLinearColor Now = Duel::Painted(Player, FLinearColor(0, 0.5f, 1));
		Player->tint.A = 0.25f;
		Player->worn[0].G = 2;
		Rival->Player->tint = Player->tint.CopyWithNewOpacity(Now.R);
		UE_LOG(LogTemp, Display, TEXT("painted %s, and %s"), *Now.ToString(), *Rival->Player->tint.ToFColor(false).ToHex());
	}
	if (Ticks == 5)
	{
		int32 All = 0, Tanks = 0;
		for (UDuelPlayer* One : Match::FindAll<UDuelPlayer>())
		{
			All += One->health;
			if (Cast<UTank>(One)) Tanks++;
			else Duel::Hurt(One, 1);
		}
		for (USpin* One : Match::FindAll<USpin>()) All += One->speed;
		UE_LOG(LogTemp, Display, TEXT("%d in all, %d tanks, %d hits of mine"), All, Tanks, Player->hits.Num());
	}
}
