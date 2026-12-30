#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Many.generated.h"

// One of several hundred of its class, which the match shares out between threads. It has a value to be summed
UCLASS()
class AOneOfMany : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AOneOfMany() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) int32 Which = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Value = 0;
};
