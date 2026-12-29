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
}

void AGate::Fire(int32 By)
{
	Shots += By;
}
