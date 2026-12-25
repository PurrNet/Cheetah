#include "Guards.h"

void AGuard::Watch()
{
	Ticks++;
	Keep(Ticks);
	Worn = Armor();
	if (Ticks == 2)
	{
		Salute(Ticks + 1);
		Cheer(TEXT("hail"), 0.5f);
	}
	if (Ticks == 4) UE_LOG(LogTemp, Display, TEXT("%s: armor %d, kept %d"), *Name(), Armor(), Kept);
}

int32 AGuard::Armor_Implementation() const
{
	return 1;
}

void AGuard::Keep_Implementation(int32 Coins)
{
	Kept += Coins;
}

FString AGuard::Name_Implementation() const
{
	return TEXT("guard");
}

void AGuard::Salute_Implementation(int32 Times)
{
	Saluted += Times;
}

void ASentry::Keep_Implementation(int32 Coins)
{
	Super::Keep_Implementation(Coins * 10);
}
