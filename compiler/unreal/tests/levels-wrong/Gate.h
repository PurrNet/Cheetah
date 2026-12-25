#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Gate.generated.h"

UCLASS()
class AGate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Next;

	SIMULATE() void Open();
};
