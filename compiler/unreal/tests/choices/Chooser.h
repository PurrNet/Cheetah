#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Chooser.generated.h"

// Calls that change something in the parts of a line that may not run: right of && and ||, a side of ?: and a loop's
// condition. The editor test calls Work on an Actor no match has, where C++ itself decides what runs, and holds each
// line the match writes to it (CheckSaid in PurrBlueprintTest.cpp)
UCLASS()
class AChooser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FString> Said;
	UPROPERTY() TArray<int32> Books;
	UPROPERTY() TMap<FString, int32> Scores;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() TObjectPtr<AChooser> Other;
	UPROPERTY() bool bLent = false; // The other one, which writes nothing by itself

	SIMULATE() void Step();
	void Work();
	void Both();
	void Sides();
	void Rounds();
	void Kept();
	void Others();
	bool Enough() { return Count > 100 || Take(50) > 100; }
	int32 Most() { return Count > 100 ? Take(-100) : Take(100); }
	int32 Take(int32 By)
	{
		Count += By;
		Say(FString::Printf(TEXT("took %d, %d"), By, Count));
		return Count;
	}
	virtual int32 Spend() { return 1; }
	void Say(const FString& What) { Said.Add(What); }
	void Is(const TCHAR* What, bool bIt) { Say(FString::Printf(TEXT("%s: %s, %d"), What, bIt ? TEXT("yes") : TEXT("no"), Count)); }
};

// It changes its Actor and says something
UCLASS()
class ABigChooser : public AChooser
{
	GENERATED_BODY()
public:
	virtual int32 Spend() override { Count += 2; return Count; }
};
