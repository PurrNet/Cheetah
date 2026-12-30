#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "ShortNumber.generated.h"

// A number written as short as it goes
UCLASS()
class AShortNumber : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FString Says = TEXT("");
	SIMULATE() void Work()
	{
		Ticks++;
		Says = FString::Printf(TEXT("%g"), Ticks * 0.5f);
	}
};
