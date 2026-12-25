#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Trap.generated.h"

UCLASS()
class ATrap : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE(WithOwner) void Spring();
	FMatchTask Watch(FMatchRewind Past);
};
