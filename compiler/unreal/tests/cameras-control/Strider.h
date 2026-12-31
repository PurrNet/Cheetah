#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Strider.generated.h"

// Walks where its player looks, and asks the camera nothing else: the control rotation alone has it sent
UCLASS()
class AStrider : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Speed = 600;

	SIMULATE(WithOwner) void Walk();
};
