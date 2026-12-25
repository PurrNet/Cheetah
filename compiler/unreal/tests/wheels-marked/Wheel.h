#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrWheel.h"
#include "Wheel.generated.h"

// A wheel has no code of its own in the match, whatever its class
UCLASS()
class UFrontWheel : public UPurrWheelComponent
{
	GENERATED_BODY()
public:
	UFrontWheel() { WheelRadius = 40; }
	SIMULATE() void Steer() { SetSteerAngle(30); }
	ON(Spawned) void Begin();
};

UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UFrontWheel> FrontLeft;
};
