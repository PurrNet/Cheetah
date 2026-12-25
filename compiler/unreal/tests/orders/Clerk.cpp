#include "Clerk.h"

namespace
{
	FString AllOf(const TArray<int32>& All)
	{
		FString Out;
		for (const int32 One : All) Out += FString::Printf(TEXT("%d "), One);
		return Out;
	}

	void Twist(int32& A, int32& B)
	{
		const int32 Was = A;
		A = B * 2;
		B = Was;
	}
}

void AClerk::Work()
{
	if (Said.Num()) return;
	Items();
	Structs();
	Maps();
	Orders();
}

void AClerk::Say(const FString& Line)
{
	Said.Add(Line);
	UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
}

// An item by an index that a call works out, and that the call it's handed to changes
void AClerk::Items()
{
	Kept = { 10, 20, 30, 40, 50, 60, 70, 80 };
	Twist(Kept[Next()], Count);
	Say(FString::Printf(TEXT("%sat %d"), *AllOf(Kept), Count));
	Count = 0;
	Raise(Kept[Next()], 5);
	const int32 Old = Kept[Next()]++;
	const int32 New = ++Kept[Next()];
	int32 A = Kept[Next()] = 7;
	A += Kept[Next()] += 9;
	Say(FString::Printf(TEXT("%sat %d, %d %d %d"), *AllOf(Kept), Count, Old, New, A));
	int32 I = 0;
	Twist(Kept[I], I);
	Say(FString::Printf(TEXT("%si %d"), *AllOf(Kept), I));
	Swap(Kept[Next() - 6], Kept[1]);
	Small = { 250, 1, 2 };
	Count = 0;
	Small[Next() - 1] += 10;
	Kept[Next()] += 1.75f;
	Say(FString::Printf(TEXT("%sat %d, %d %d"), *AllOf(Kept), Count, Small[0], Small[1]));
	if (Kept[Next()]++ > 3 && --Kept[Next()] < 100) Say(FString::Printf(TEXT("%sat %d"), *AllOf(Kept), Count));
}

void AClerk::Structs()
{
	Piles.SetNum(4);
	Count = 0;
	const int32 Took = Piles[Next()].Take(2);
	Piles[Next()].Add(1).Add(2);
	Piles[Next()].Add(3).At(0) += 4;
	Count = 2;
	Raise(Piles[Next() - 1].At(1), 10);
	Both(Piles[2].Kept[Next() - 4], Piles[3].Left);
	FPile& Row = Piles[Next() - 5];
	Row.Left += 1;
	Row.Left += 1;
	for (int32& One : Piles[Next() - 4].Kept) One *= 2;
	Swap(Piles[Next() - 7].Left, Piles[1].Left);
	Kept.Find(80, Kept[Next() - 8]);
	Say(FString::Printf(TEXT("%sat %d, took %d"), *AllOf(Kept), Count, Took));
	for (const FPile& One : Piles) Say(FString::Printf(TEXT("left %d kept %s"), One.Left, *AllOf(One.Kept)));
}

void AClerk::Maps()
{
	Count = 0;
	Raise(Named.FindOrAdd(Next()), 3);
	Named.Add(Next(), 1);
	Raise(Named[Next() - 1], 4);
	Named[Next() - 2]++;
	Named.FindOrAdd(Next()) += 2;
	Say(FString::Printf(TEXT("%d of them, %d %d %d, at %d"), Named.Num(), Named[1], Named[2], Named[5], Count));
}

void AClerk::Orders()
{
	Kept = { 0, 0, 0, 0, 0, 0, 0, 0 };
	Count = 0;
	Kept[Next()] = Next();
	Kept[Count] = Next();
	Kept[Next()] = Count;
	int32 I = 5;
	Kept[I] = I++;
	Kept[I++] = I * 10;
	Kept[Next() - 5] += Next();
	Say(FString::Printf(TEXT("%sat %d, i %d"), *AllOf(Kept), Count, I));
	Count += Next();
	Count -= Next() * 3;
	I += I++;
	Piles[1].Left += Piles[1].Take(2);
	Say(FString::Printf(TEXT("count %d, i %d, left %d"), Count, I, Piles[1].Left));
}
