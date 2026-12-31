#include "Boxer.h"

ABoxer::ABoxer()
{
	Player = CreateDefaultSubobject<URingPlayer>(TEXT("Player"));
	Cymbal = CreateDefaultSubobject<UCymbal>(TEXT("Cymbal"));
}

void ABoxer::Rest()
{
	if (!bMine) return;
	Ticks++;
	if (Ticks == 1) Player->health = 30;
	if (Ticks == 2)
	{
		// The match's own calls run as the tick ends, and it needs to own nothing
		Player->Heal(20);
		FRingBadge Badge;
		Badge.stars = 4;
		Badge.of = this;
		Player->Mark({ 1, 2, 3 }, Badge, FPlayerID());
		UE_LOG(LogTemp, Display, TEXT("%d and %d marks as it asks"), Player->health, Player->marks);
	}
	if (Ticks == 3)
	{
		UE_LOG(LogTemp, Display, TEXT("%d and %d marks after"), Player->health, Player->marks);
		Player->Strike(15, this);
		Cymbal->Strike(7.5f);
	}
	if (Ticks == 4)
	{
		UE_LOG(LogTemp, Display, TEXT("struck to %d, sore %d, the cymbal at %f"), Player->health, Sore, Cymbal->speed);
		FRingHit Hit;
		Hit.damage = 3;
		Send(Hit);
		Match::Send(FRingRoundOver{ .number = 9 });
	}
	if (Ticks == 5)
	{
		UE_LOG(LogTemp, Display, TEXT("sore %d after round %d"), Sore, Rounds);
		Player->Set();
		Ring::Restart();
		Ring::Pause(5);
	}
	if (Ticks == 7)
	{
		// One called as the library's namespace is itself all the same
		FKnuckles Ring;
		Ring.Each++;
		UE_LOG(LogTemp, Display, TEXT("%d again in round %d, with %d knuckles"), Player->health, Rounds, Ring(2));
	}
}

void ABoxer::Potion()
{
	Player->Heal(20);
	Player->SendCommand<&URingPlayer::Heal>(1);
}

void ABoxer::Again()
{
	Ring::Restart();
}

void ABoxer::Report(ASimulatedActor* Of)
{
	FRingBadge Badge;
	Badge.stars = 5;
	Badge.at = FVector(1, 2, 3);
	Badge.of = Of;
	Player->Mark({ 1, 2 }, Badge, OwnerId, 40, ERingSide::Red, TEXT("Ann"));
	Player->Strike(10, Of);
}

void ABoxer::Flash(const FRingHit& Hit)
{
	Flashes++;
	Pain += Hit.damage;
	By = Hit.by;
}

void ABoxer::Banner(const FRingRoundOver& Round)
{
	Banners++;
	Shown = Round.number;
}

void ABoxer::Heard()
{
	Rings++;
}
