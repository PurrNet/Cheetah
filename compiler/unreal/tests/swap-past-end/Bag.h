#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Bag.generated.h"

// A Swap with an index the array doesn't have changes nothing
UCLASS()
class ABag : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Items;

	SIMULATE() void Swaps()
	{
		if (Match::Tick() != 1) return;
		Items = {1, 2, 3, 4};
		Items.Swap(1, 9);
		Items.Swap(9, 2);
		int32 Past = Items.Num();
		Items.Swap(0, Past);
		Items.Swap(Items.Find(7), 3);
		UE_LOG(LogTemp, Display, TEXT("%d %d %d %d"), Items[0], Items[1], Items[2], Items[3]);
		Items.Swap(0, Past - 1);
		UE_LOG(LogTemp, Display, TEXT("%d %d %d %d"), Items[0], Items[1], Items[2], Items[3]);
	}
};
