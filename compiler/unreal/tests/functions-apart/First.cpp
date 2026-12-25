#include "Twins.h"

static constexpr int32 Step = 2;
static int32 Raised(int32 Value) { return Value + Step; }

int32 Halved(int32 Value) { return Value / 2; } // Second.cpp declares it

// This file's: Second.cpp's Swap is Unreal's
static int32 Swap(int32& A, int32& B)
{
	A = B;
	return A;
}

static int32 Kept(int32 Value);

namespace Rules
{
	static constexpr int32 Step = 50;
	int32 Up(int32 Value) { return Value + Step; }
}

void ATwins::First()
{
	Sum = Raised(Sum) + Step + Most;
	Sum = Rules::Up(Sum) + Rules::Step;
	int32 A = 1, B = 2;
	Firsts = Swap(A, B) + B + Kept(4); // 2 + 2 + 5
}

static int32 Kept(int32 Value) { return Value + 1; }
