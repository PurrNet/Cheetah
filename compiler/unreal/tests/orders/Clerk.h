#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Clerk.generated.h"

USTRUCT()
struct FPile
{
	GENERATED_BODY()
	UPROPERTY() int32 Left = 5;
	UPROPERTY() TArray<int32> Kept;

	int32 Take(int32 Much)
	{
		Left -= Much;
		return Left;
	}

	FPile& Add(int32 One)
	{
		Kept.Add(One);
		return *this;
	}

	int32& At(int32 I) { return Kept[I]; }
};

// What a line changes is found once, and in C++'s order: what's right of an = first, then where it goes
UCLASS()
class AClerk : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FString> Said;
	UPROPERTY() TArray<int32> Kept;
	UPROPERTY() TArray<uint8> Small;
	UPROPERTY() TArray<FPile> Piles;
	UPROPERTY() TMap<int32, int32> Named;
	UPROPERTY() int32 Count = 0;

	SIMULATE() void Work();
	void Items();
	void Structs();
	void Maps();
	void Orders();

	int32 Next() { return ++Count; }
	void Raise(int32& A, int32 By) { A += By; }
	void Both(int32& A, int32& B)
	{
		const int32 Was = A;
		A = B;
		B = Was + 1;
	}

	void Say(const FString& Line);
};
