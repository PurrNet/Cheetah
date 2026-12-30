#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Heap.generated.h"

// The least first, by a heap
UCLASS()
class AHeap : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() TArray<int32> All;
	UPROPERTY() int32 Least = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		All.HeapPush(Ticks * 7 % 10);
		All.HeapPush(Ticks * 3 % 10);
		All.HeapPop(Least);
	}
};
