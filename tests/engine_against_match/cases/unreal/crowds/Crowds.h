#pragma once

#include "CoreMinimal.h"
#include "Many.h"
#include "Crowds.generated.h"

// Writes itself another name each tick, of another length
UCLASS()
class ANamed : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Said = TEXT("");
	SIMULATE() void Say()
	{
		Ticks++;
		Said = FString::Printf(TEXT("%d:"), Which);
		for (int32 i = 0; i < (Ticks + Which) % 9; i++) Said += TEXT("again ");
		Value = Said.Len();
	}
};

// Writes a line anew each tick, a number at a time
UCLASS()
class AScribe : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Said = TEXT("");
	SIMULATE() void Write()
	{
		Ticks++;
		Said = TEXT("");
		for (int32 i = 0; i < (Ticks + Which) % 6; i++) Said += FString::Printf(TEXT(" %d%s"), i * Ticks, i % 2 == 0 ? TEXT("!") : TEXT(""));
		Value = Said.Len();
	}
};

// Writes down whom it sees along its X, as one that looks for something to use or to shoot at
UCLASS()
class ASeer : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Said = TEXT("");
	SIMULATE() void Look()
	{
		Ticks++;
		TArray<FHitResult> All;
		Match::LineTraceMultiForObjects(All, GetActorLocation(), GetActorLocation() + FVector(1500, 0, 0), FCollisionObjectQueryParams::AllObjects, this);
		Said = TEXT("");
		for (const FHitResult& One : All) Said += FString::Printf(TEXT(" %d%s"), int32(One.Distance), One.bBlockingHit ? TEXT("!") : TEXT(""));
		Value = All.Num();
		AddActorWorldOffset(FVector(0, 0, (Ticks + Which) % 40 < 20 ? 10 : -10)); // Over some of them, and under them again
	}
};

// One of a train. Each goes behind the one before it
UCLASS()
class AWagon : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AWagon> Before;
	SIMULATE() void Roll()
	{
		if (Before == nullptr) AddActorWorldOffset(FVector(10, 0, 0));
		else SetActorLocation(Before->GetActorLocation() - FVector(100, 0, 0));
	}
};

// Keeps a list that grows and shrinks
UCLASS()
class AListed : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Kept;
	SIMULATE() void Keep()
	{
		Ticks++;
		if ((Ticks + Which) % 20 < 12) Kept.Add(Ticks * Which);
		else if (Kept.Num() > 0) Kept.RemoveAt(0);
		Value = 0;
		for (const int32 One : Kept) Value += One % 7;
	}
};

// Takes from the one before it what that has now, which is new or old by who is called first
UCLASS()
class AAfter : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AAfter> Before;
	SIMULATE() void Take()
	{
		Ticks++;
		if (Before == nullptr) Value = Ticks;
		else Value = Before->Value;
	}
};

// Lives for a while, and is one of those that a source makes
UCLASS()
class ASpark : public AOneOfMany
{
	GENERATED_BODY()
public:
	SIMULATE() void Burn()
	{
		Ticks++;
		if (Ticks == 12) Destroy();
	}
};

// Makes sparks, and takes a life of the one it aims at
UCLASS()
class ASource : public AOneOfMany
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AOneOfMany> Aims;
	UPROPERTY(EditAnywhere) bool bSparks = false;
	SIMULATE() void Go()
	{
		Ticks++;
		if (bSparks && (Ticks + Which) % 15 == 0) Match::Spawn<ASpark>(GetActorLocation() + FVector(0, 0, 50));
		if (IsValid(Aims)) Aims->Value += Which % 3;
	}
};
