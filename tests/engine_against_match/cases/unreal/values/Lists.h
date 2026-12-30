#pragma once

#include "CoreMinimal.h"
#include "Algo/Reverse.h"
#include "Simulated.h"
#include "Lists.generated.h"

USTRUCT()
struct FScore
{
	GENERATED_BODY()
	UPROPERTY() int32 Who = 0;
	UPROPERTY() int32 Points = 0;
};

// What an array holds after each thing a game does to one
UCLASS()
class ALists : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() TArray<int32> All;
	UPROPERTY() TArray<FScore> Scores;
	UPROPERTY() FString Holds = TEXT("");
	UPROPERTY() FString Ranks = TEXT("");
	UPROPERTY() int32 Gave = 0;
	UPROPERTY() int32 Found = 0;
	UPROPERTY() bool bHas = false;

	FString Told(const TArray<int32>& Of) const
	{
		FString Out = TEXT("");
		for (const int32 One : Of) Out += FString::Printf(TEXT(" %d"), One);
		return Out;
	}
	SIMULATE() void Work()
	{
		Ticks++;
		if (Ticks == 1) for (int32 i = 0; i < 10; i++) All.Add((i * 7) % 10);
		if (Ticks == 2) All.Insert(99, 3);
		if (Ticks == 3) All.RemoveAt(2);
		if (Ticks == 4) All.RemoveAtSwap(1);
		if (Ticks == 5) Gave = All.AddUnique(7);
		if (Ticks == 6) Gave = All.AddUnique(70);
		if (Ticks == 7) Gave = All.Remove(8);
		if (Ticks == 8) Gave = All.RemoveSwap(99);
		if (Ticks == 9) Gave = All.Pop();
		if (Ticks == 10) All.Append({ 5, 5, 6, 3 });
		if (Ticks == 11) Gave = All.RemoveAll([](int32 One) { return One == 5; });
		if (Ticks == 12) All.Sort();
		if (Ticks == 13) All.Sort([](const int32& A, const int32& B) { return A > B; });
		if (Ticks == 14) All.Swap(0, 2);
		if (Ticks == 15) Algo::Reverse(All);
		if (Ticks == 16) All.SetNum(4);
		if (Ticks == 17) All.SetNum(6);
		if (Ticks == 18) All.Insert({ 1, 2 }, 1);
		if (Ticks == 19) Gave = All.RemoveSingle(0);
		if (Ticks == 20) All.Init(4, 3);
		if (Ticks == 21) All = { 9, 1, 8, 2, 7 };
		if (Ticks == 25) All.EmplaceAt(1, 42);
		if (Ticks == 26) All.RemoveAt(0, 2);
		if (Ticks == 27) All.Empty();
		if (Ticks > 28) All.Add(Ticks % 5);
		Found = All.Find(8);
		bHas = All.Contains(7);
		Holds = Told(All);
		// As a table of scores: those alike keep their order, or don't
		if (Ticks < 20) { FScore One; One.Who = Ticks; One.Points = (Ticks * 5) % 4; Scores.Add(One); }
		TArray<FScore> Ranked = Scores;
		Ranked.StableSort([](const FScore& A, const FScore& B) { return A.Points > B.Points; });
		Ranks = TEXT("");
		for (const FScore& One : Ranked) Ranks += FString::Printf(TEXT(" %d:%d"), One.Who, One.Points);
	}
};

// Sort, where some are alike: Unreal's isn't stable, and what it does is the same each time
UCLASS()
class ASorted : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() TArray<FScore> Scores;
	UPROPERTY() FString Ranks = TEXT("");
	SIMULATE() void Work()
	{
		Ticks++;
		FScore One;
		One.Who = Ticks;
		One.Points = (Ticks * 5) % 4;
		Scores.Add(One);
		TArray<FScore> Ranked = Scores;
		Ranked.Sort([](const FScore& A, const FScore& B) { return A.Points > B.Points; });
		Ranks = TEXT("");
		for (const FScore& Next : Ranked) Ranks += FString::Printf(TEXT(" %d:%d"), Next.Who, Next.Points);
	}
};
