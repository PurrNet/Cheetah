#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Shop.generated.h"

// What no line changes: a file's, a namespace's, a class's and a function's own, numbers, vectors, texts, structs and
// arrays of them. Then changes whose value a line goes on with. The editor test calls Work on an Actor no match has,
// where Unreal itself answers, and holds each line the match writes to it (CheckSaid in PurrBlueprintTest.cpp)
namespace Tuning
{
	extern const int32 Most;
	constexpr float Reach = 2.5f;
	constexpr float Slow = 1.5f, Fast(3);
}

namespace Uphill
{
	constexpr int32 Slots = 100;
	constexpr int32 Next = Slots + 1;
}

namespace Downhill
{
	constexpr int32 Slots = 200;
	constexpr int32 Next = Slots - 1;
}

USTRUCT()
struct FWare
{
	GENERATED_BODY()

	FWare() = default;
	FWare(int32 InCost, float InWeight = 1.5f) : Cost(InCost), Weight(InWeight), Where(InCost, 0, InWeight) { }
	explicit FWare(const FString& InName) : FWare(4) { Name = InName; }

	UPROPERTY() FString Name;
	UPROPERTY() int32 Cost = 3;
	UPROPERTY() float Weight{0.5f};
	UPROPERTY() FVector Where{1, 2, 3};
};

USTRUCT()
struct FSpot
{
	GENERATED_BODY()

	UPROPERTY() int32 Row = 0;
	UPROPERTY() float Height = 0;
};

USTRUCT()
struct FSpan
{
	GENERATED_BODY()

	int32 From = 3, To = 8, Step{2};
	FString First = TEXT("a, b"), Last;
};

UCLASS()
class AShop : public ASimulatedActor
{
	GENERATED_BODY()
public:
	static constexpr int32 Slots = 4;
	static constexpr int32 Twice = Slots * 2;
	static constexpr int32 Reach = 30;
	static constexpr int32 Half = Reach / 2;
	static constexpr int32 Wide = 7, High = 6;
	static inline const FVector Near{1, 2, 3}, Far = FVector(4, 5, 6);
	static const TArray<int32> Costs;
	static const FVector Door;
	static inline const FString Title = TEXT("shop");

	UPROPERTY() TArray<FString> Said;
	UPROPERTY() FWare Strong = FWare(500);
	UPROPERTY() FWare Light{5, 0.25f};
	UPROPERTY() int32 Count = 0;
	UPROPERTY() TArray<int32> Kept;

	SIMULATE() void Step()
	{
		if (Said.Num() > 0) return;
		Work();
		for (const FString& One : Said) { UE_LOG(LogTemp, Display, TEXT("%s"), *One); }
	}
	void Work();

private:
	void Constants();
	void Texts();
	void Changes();
	void Numbers();
	void Several();
	void Chained();
	void Say(const FString& What) { Said.Add(What); }
	int32 Next() { return ++Count; }
};
