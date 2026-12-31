#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Sorter.generated.h"

UENUM()
enum class ERank : uint8 { Low, Mid, High };

USTRUCT()
struct FStack
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() int32 Count = 1;
	UPROPERTY() float Weight = 0.5f;
	UPROPERTY() ERank Rank = ERank::Low;
	UPROPERTY() TArray<int32> Marks;
};

// TArray's methods and lambdas in the match. The editor test calls Work on an Actor no match has, where Unreal itself
// answers, and holds each line the match writes to it (CheckSaid in PurrBlueprintTest.cpp)
UCLASS()
class ASorter : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FString> Said;
	UPROPERTY() TArray<int32> Books;
	UPROPERTY() TArray<FString> Names;
	UPROPERTY() TArray<FStack> Stacks;
	UPROPERTY() TMap<FString, int32> Scores;
	UPROPERTY() TSet<int32> Seen;
	UPROPERTY() TArray<TObjectPtr<ASorter>> Others;
	UPROPERTY() int32 Least = 2;
	UPROPERTY() int32 Hp = 0;
	UPROPERTY() int32 Shelves = 0;
	UPROPERTY() bool bLent = false; // One of the others, which write nothing by themselves

	SIMULATE() void Step()
	{
		if (Said.Num() > 0 || bLent) return;
		if (Others.IsEmpty())
		{
			for (int32 I = 0; I < 3; I++)
			{
				ASorter* One = Match::Spawn<ASorter>(FVector(100 * I, 0, 0));
				One->bLent = true;
				Others.Add(One);
			}
			return;
		}
		Work();
		for (const FString& One : Said) UE_LOG(LogTemp, Display, TEXT("%s"), *One);
	}
	void Work();
	void Plain();
	void Asks();
	void Sorts();
	void Removes();
	void Keeps();
	void Algos();
	void Maps();
	void Sets();
	void Walks();
	void Actors();
	static FStack Stack(const TCHAR* Name, int32 Count, float Weight, ERank Rank);
	int32 Key(int32 One) const { return (One * 7) % 11 + Least; }
	bool IsWeak() const { return Hp < 20; }
	int32 Shelve() { return ++Shelves; }
	void Say(const FString& What) { Said.Add(What); }
	void Show(const TCHAR* What, const TArray<int32>& All)
	{
		FString Line = What;
		for (const int32 One : All) Line += FString::Printf(TEXT(" %d"), One);
		Say(Line);
	}
	void ShowNames(const TCHAR* What, const TArray<FString>& All) { Say(FString::Printf(TEXT("%s %s"), What, *FString::Join(All, TEXT(",")))); }
	void ShowStacks(const TCHAR* What)
	{
		FString Line = What;
		for (const FStack& One : Stacks) Line += FString::Printf(TEXT(" %s:%d"), *One.Name, One.Count);
		Say(Line);
	}
};
