// A constraint that no code names: the class code spawns holds itself by one, so the editor asks for them (--constraints)
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"

UCLASS()
class AShutter : public ASimulatedActor // Its Blueprint has a Physics Constraint, which holds its top edge to the world
{
	GENERATED_BODY()

public:
	SIMULATE() void Swing()
	{
		if (Match::Tick() % 30 == 0) UE_LOG(LogTemp, Display, TEXT("hangs at %d"), FMath::RoundToInt32(GetActorLocation().Z / 10));
	}
};

UCLASS()
class AShop : public ASimulatedActor
{
	GENERATED_BODY()

public:
	SIMULATE() void Open()
	{
		if (Match::Tick() == 1) Match::Spawn<AShutter>(GetActorTransform());
	}
};
