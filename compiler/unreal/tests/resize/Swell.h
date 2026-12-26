#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "PurrWheel.h"
#include "Swell.generated.h"

// One that code gives another scale while the match runs: its shapes go by it from then on, as Unreal's do
UCLASS()
class ASwell : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASwell();
	UPROPERTY() FVector Grows = FVector::OneVector; // Its scale from tick 60, which it comes to from tick 30 on
	SIMULATE() void Step();
};

// What rests on one of them, which says how high before it grows, after, and once it's of no size
UCLASS()
class AFeather : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFeather();
	UPROPERTY() int32 On = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
};

// A block that's put on another, and is as large as that makes it from then on
UCLASS()
class ABonnet : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ASwell> On;
	SIMULATE() void Step();
};

// Its wheels are as large as it is, and hold it up as high
UCLASS()
class AToy : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Wheel;
	SIMULATE() void Step();
};
