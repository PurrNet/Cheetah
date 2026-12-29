#include "Guard.h"

AGuard::AGuard()
{
	Vital = CreateDefaultSubobject<UVital>(TEXT("Vital"));
}

void UVital::Hurt(int32 By)
{
	Hp -= By;
}

void AGuard::March()
{
	if (++Turn > 1) return;
	if (!Foe) Foe = this;
	const int32 Before = Vital->Hp;
	Foe->Vital->Hp -= 3;
	Seen = Vital->Hp;
	Foe->Vital->Hurt(1);
	Called = Left();
	Copied = Before;
	Take(Foe->Vital);
	Strike(Foe->Vital);
}

void AGuard::Take(UVital* From)
{
	From->Hp -= 2;
	Taken = Vital->Hp;
}

void AGuard::Strike(UVital* From)
{
	From->Hurt(1);
	Struck = Vital->Hp;
}

void AGuard::Say()
{
	if (Turn == 1) UE_LOG(LogTemp, Display, TEXT("before %d seen %d called %d taken %d struck %d now %d"), Copied, Seen, Called, Taken, Struck, Vital->Hp);
}
