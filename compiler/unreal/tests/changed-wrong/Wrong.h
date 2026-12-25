// What ON_CHANGED can't watch or hand over, each with what to write
#pragma once

#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT()
struct FNamed
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
};

UCLASS()
class UTank : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Current = 0;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 0;
	UPROPERTY() FVector Aim = FVector::ZeroVector;
	UPROPERTY() FString Title;
	UPROPERTY() TArray<int32> Bag;
	UPROPERTY() FNamed Named;
	UPROPERTY() FMatchTask Waiting;
	UPROPERTY() TObjectPtr<UTank> Tank;
	static constexpr int32 Most = 10;
	int32 Shown = 0;

	ON_CHANGED(Hq) void Misspelt() {}
	ON_CHANGED(Shown) void Own() {}
	ON_CHANGED(Most) void Never() {}
	ON_CHANGED(Tank) void Part() {}
	ON_CHANGED(Title) void Text() {}
	ON_CHANGED(Bag) void Container() {}
	ON_CHANGED(Named, Local) UFUNCTION() void Inside();
	ON_CHANGED(Waiting) void Task() {}
	ON_CHANGED(Hp) void Fraction(float Was) {}
	ON_CHANGED(Aim) void Three(const FVector& Was, const FVector& Now, float More) {}
	ON_CHANGED(Hp) void Through(int32& Was) {}
	ON_CHANGED(Hp) void Backwards(int32 NewHp) {}
	ON_CHANGED(Hp) int32 Gives() { return 1; }
	ON_CHANGED(Hp, Local) void Unfound(int32 Was);
	ON_CHANGED(Hp, Local, After = Backwards) UFUNCTION() void Ordered();
	ON_CHANGED(Hp, Local) UFUNCTION() void BackwardsHere(int32 NowHp);
	ON_CHANGED(Hp, After = Turned) void Other() {}
	ON_CHANGED(Aim) void Turned() {}
};
