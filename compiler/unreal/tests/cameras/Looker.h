#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Looker.generated.h"

class UInputAction;

// The player's camera and screen
UCLASS()
class ALooker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() FVector From;
	UPROPERTY() FVector Way;
	UPROPERTY() FRotator Turned;
	UPROPERTY() double Across = 0;
	UPROPERTY() int32 Down = 0;
	UPROPERTY() FPlayerID Watching;
	UPROPERTY() int32 Taps = 0;
	UPROPERTY() float PinchX = 0;

	SIMULATE(WithOwner) void Aim();
	SIMULATE(WithOwner, After = Aim) void Point();
	SIMULATE(After = Point) void Watch();
	SIMULATE(WithOwner) void Feel();     // Its player's fingers
	ON(Spawned) FMatchTask Later();
	void Lift();                          // ...called by one that has the player's input
	FVector EyeOf(FPlayerID Who) const;
	static float WideOf(const FPlayerCamera& Cam) { return Cam.bOrthographic ? Cam.OrthoWidth : Cam.FOV; }
};

UCLASS()
class ALever : public ASimulatedActor
{
	GENERATED_BODY()
};
