#pragma once

#include "Simulated.h"
#include "Hand.generated.h"

UCLASS()
class AHand : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<int32> Cards;
	UPROPERTY() int32 Least = 3;

	SIMULATE() void Named() { Cards.RemoveAll([N = Least](int32 One) { return One < N; }); }
	SIMULATE() void Changes()
	{
		int32 Seen = 0;
		Cards.RemoveAll([Seen](int32 One) mutable { return ++Seen > 2; });
	}
};
