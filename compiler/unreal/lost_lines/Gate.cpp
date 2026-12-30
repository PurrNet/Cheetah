// A game whose lines the lowering loses once it's broken on purpose (run.mjs), which the comments name
#include "Gate.h"

void AGate::Tick()
{
	int32 Left = 3;
	while (Left > 0) // lost: early
	{
		Left -= 1; // lost: early
	}
	if (Open > 2)
	{
		Open = 0; // lost: skips
		Shots = 1;
	}
	else
	{
		Open += 1; // lost: half
	}
	Fire(2); // lost: refused
	[&]() { Shots += 1; }(); // lost: refused
	Shots = static_cast<int32>(Speed); // lost: gives_up
	Speed = FMath::Abs(Speed); // wrong: misnames
	if ((Open > 3 && Bump(1)) || (Open > 4 && Bump(2))) // lost: one_side:19, one_side:44
	{
		Shots = 0;
	}
}

void AGate::Fire(int32 By)
{
	Shots += By;
}

bool AGate::Bump(int32 By)
{
	Open += By;
	Shots += 1;
	return Open > 5;
}
