#include "Gate.h"

// A return may give what gives nothing
void AGate::Tick()
{
	if (Age > 3) return Fire(Bump(2));
	FireAgain(1);
}

// How much room is asked for is nothing to the match, but what works it out is done
void AGate::Empty()
{
	auto Many = [&]() { return Bump(1); };
	Items.Reserve(Many());
	Items.Reset(Bump(2));
	Scores.Reserve(Bump(3) + Many());
}

void AGate::Lists()
{
	Age = Items.IsValidIndex(Bump(1)) ? 1 : 0;
	Items[Bump(1) % 3] = Bump(2);
	Pick(3)->Items.Add(Bump(4));
	Pick(5)->Age += Bump(6);
	Scores.FindOrAdd(Bump(7)) += Bump(8);
}

void AGate::Asks()
{
	if ((Age > 2 && Bump(1) > 0) || (Other && Other->Bump(2) > 1)) Age = 0;
	const int32 Got = Bump(3) > 2 ? Bump(4) : Bump(5);
	switch (Bump(6))
	{
	case 1: Fire(Got); break;
	case 1 + 1: Fire(Bump(7)); break;
	default: break;
	}
	for (int32 I = Bump(1); I < Bump(9); I += Bump(2)) Fire(I);
}

int32 AGate::Bump(int32 By)
{
	Shots = Shots * 10 + By;
	return By;
}

void AGate::Fire(int32 By)
{
	Shots += By;
}

void AGate::FireAgain(int32 By)
{
	return Fire(By + 1);
}

AGate* AGate::Pick(int32 By)
{
	Bump(By);
	return this;
}
