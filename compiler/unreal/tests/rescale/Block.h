#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Block.generated.h"

// A block of a meter whose class is spawned at twice its scale: its box is sized by it, as Unreal sizes its collision
UCLASS()
class ABlock : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABlock();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
};

// What spawns one at a scale: the lowering then sizes a spawned class's shapes by it
UCLASS()
class ABuilder : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Build();
};
