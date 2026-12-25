#include "Wrong.h"

static void Raise(int32& Value) { Value++; }
static void RaiseAll(float& Value) { Value++; }
static int32 Read(const FPart& Part) { return Part.Count; }
static void Change(FPart& Part) { Part.Count++; }

int32 Two(int32 A, float B) { return A; }
int32 Two(float A, int32 B) { return B; }

namespace Rules
{
	static int32 Cost(int32 Value) { return Value * 2; }
}

void AWrong::Step()
{
	const int32 Fixed = 3;
	int32 Moves = 3;
	Hp = Nowhere(Moves);
	Raise(Fixed);
	Raise(3);
	Raise(Moves + 1);
	RaiseAll(Moves);
	Hp = Read(Moves);
	Hp = Read();
	Hp = Read(Part, 2);
	Change(Moves);
	Hp = Two(1, 2);
	Hp = Rules::Price(3);
	Hp = Cost(3);
	Hp = Rule::Cost(3);
	Part.First() = 4;
	Part.Grow(3);
	Part.Add();
	Part.Add(TEXT("three"));
	Hp = Part.Missing();
	const FPart Kept = Part;
	Kept.Add(2);
	const FOver Made = { 1, 2 };
	const FOver Placed(1, 2);
	if (Part == Kept) Hp = 1;
	if (Part < Kept) Hp = 1;
	Part += Kept;
	if (Part) Hp = 1;
	Part(3);
	Part = 3;
	Part = Over;
	Other->Part.Count = FPart::Add(3);
	Hp = Unknown(3);
	Raise(Aim.X);
	Hp = FPart(1, 2).Count;
	Hp = Own();
	Hp = Halved(3).Count;
}

static int32 Counter = 0;
static const TArray<int32> Costs = { 1, 2 };
const TMap<int32, int32> AWrong::Prices = { { 1, 2 } };
template <typename T> static T Larger(T A, T B) { return A > B ? A : B; }
static auto Guessed(float X) { return X; }

void AWrong::Constant()
{
	Hp = Counter;
	Counter++;
	Hp = Unsaid + Prices[1];
	Costs[0] = 3;
	Costs.Add(3);
	Hp = Larger(1, 2);
	Hp = Guessed(3);
	Hp = (Own(3))++;
	GEngine->AddOnScreenDebugMessage(-1, 1, FColor::Red, TEXT("no"));
}
