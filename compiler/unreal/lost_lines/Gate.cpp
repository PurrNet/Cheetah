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
	if ((Open > 3 && Bump(1)) || (Open > 4 && Bump(2))) // lost: one_side:19, one_side:44, again:19, again:44
	{
		Shots = 0;
	}
	if (Open > 5 && Match::RandRange(1, 6) > 5) Shots = 2; // lost: one_side:18, again:18
	if (Open > 7 && FMath::Max(Shots, 1) > 5) Shots = 2; // (which does nothing but work a value out)
	auto Both = [&]() { if (Open > 8 && Bump(3)) Shots = 3; }; // lost: one_side:38, again:38
	Both(); // lost: refused
	Both(); // lost: refused
	Sell(); // lost: refused
	Name.FindChar(TEXT('a'), Shots); // lost: refused
	Marks.Find(3, Shots); // lost: refused
	if (Open > 9 && Name.FindLastChar(TEXT('a'), Shots)) Open = 9; // lost: one_side:18, again:18
	if (Open > 9 && (Marks.Find(3) > 1 || Name.Find(Name, ESearchCase::CaseSensitive) > 1)) Open = 9; // (which write in nothing)
}

void AGate::Sell()
{
	if (Worth() > 0 && Bump(4)) Shots = 4; // lost: one_side:21, again:21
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
