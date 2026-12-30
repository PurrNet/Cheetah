#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Tables.generated.h"

// Maps and sets, and the order a loop goes over them in
UCLASS()
class ATables : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() TMap<int32, int32> Counts;
	UPROPERTY() TMap<FName, float> Prices;
	UPROPERTY() TSet<int32> Seen;
	UPROPERTY() FString Pairs = TEXT("");
	UPROPERTY() FString Names = TEXT("");
	UPROPERTY() FString Set = TEXT("");
	UPROPERTY() int32 Many = 0;
	UPROPERTY() int32 Gave = 0;
	UPROPERTY() int32 Ref = 0;
	UPROPERTY() bool bHas = false;

	SIMULATE() void Work()
	{
		Ticks++;
		const int32 Key = (Ticks * 13) % 17;
		Counts.FindOrAdd(Key)++;
		if (Ticks % 5 == 0) Gave = Counts.Remove((Ticks * 3) % 17);
		if (Ticks == 12) Counts.Add(3, 100);
		if (Ticks == 14) Counts.Add(3, 101);
		if (Ticks == 40) Counts.KeySort([](int32 A, int32 B) { return A < B; });
		if (const int32* Has = Counts.Find(3)) Ref = *Has;
		bHas = Counts.Contains(Key + 1);
		Many = Counts.Num();
		Pairs = TEXT("");
		for (const TPair<int32, int32>& One : Counts) Pairs += FString::Printf(TEXT(" %d=%d"), One.Key, One.Value);
		if (Ticks == 2) Prices.Add(TEXT("Sword"), 10);
		if (Ticks == 3) Prices.Add(TEXT("Bow"), 7.5f);
		if (Ticks == 4) Prices.Add(TEXT("sword"), 12); // A name has no case
		if (Ticks == 6) Prices.Remove(TEXT("Bow"));
		if (Ticks == 7) Prices.Add(TEXT("Axe"), 3);
		Names = TEXT("");
		for (const TPair<FName, float>& One : Prices) Names += FString::Printf(TEXT(" %s=%.1f"), *One.Key.ToString(), One.Value);
		bool bWas = false;
		Seen.Add(Key % 7, &bWas);
		if (Ticks % 6 == 0) Seen.Remove(Ticks % 7);
		if (Ticks == 30) Seen.Empty();
		Set = bWas ? TEXT("had") : TEXT("new");
		for (const int32 One : Seen) Set += FString::Printf(TEXT(" %d"), One);
	}
};
