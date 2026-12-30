#pragma once
#include "Simulated.h"
#include "Knocker.generated.h"

// The match's own type of a name two .cpp files have for themselves
USTRUCT()
struct FSwing
{
	GENERATED_BODY()
	UPROPERTY() FVector To = FVector(0, 0, 100);
};

UCLASS()
class AKnocker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FSwing Last;
	SIMULATE() void Ring() { Last.To.X += 1.0; }
};
