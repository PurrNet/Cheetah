#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Late.generated.h"

// With Prediction set to Delay no machine predicts, so nothing asks
UCLASS()
class ALate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;

	SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const { return Target == Player; }
};
