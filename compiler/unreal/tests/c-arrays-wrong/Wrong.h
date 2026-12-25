#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AGrid : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Rows()
	{
		int32 Cells[2][2] = { { 1, 2 }, { 3, 4 } };
	}
	SIMULATE() void Order()
	{
		int32 Steps[3];
		Steps[0] = 1;
	}
	SIMULATE() void Some()
	{
		const float Costs[4] = { 1, 2 };
	}
};
