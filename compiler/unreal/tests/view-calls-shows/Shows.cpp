#include "Shows.h"

void AShown::Work()
{
	Writes(1);
	Plays();
	Reads(2);
}

void AShown::Heal(int32 By) { Hp += By; }
void AShown::Lose(int32 By) { Hp -= By; }

// It plays on this machine: what it changes of the match is undone, each line of these
void AShown::Writes(int32 To)
{
	Flash = To;
	Hp = To;
	Foe->Hp -= 1;
	Lose(1);
	Heal(1);
	Work();
	SetActorLocation(FVector(1, 2, 3));
}

void AShown::Plays() { Flash = 1; }
void AUnder::Plays() { Hp = 0; }

// None of these is: it reads the match, calls another VIEW_CALL as plain C++ and asks with a command
void AShown::Reads(int32 To)
{
	Flash = Hp + To;
	Plays();
	if (Foe) Foe->Reads(To - 1);
	SendCommand<&AShown::Heal>(1);
}
