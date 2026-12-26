#pragma once
#include "Simulated.h"

// Several inputs, each of which plain code sets on its own: a method takes those it wants, in any order
USTRUCT(BlueprintType)
struct FMoveInput : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY() FVector2D Direction = FVector2D::ZeroVector;
	UPROPERTY() bool bJump = false;
	float Forward() const { return Direction.Y; }
};

USTRUCT(BlueprintType)
struct FAimInput : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(meta = (Absolute)) float Yaw = 45;
	UPROPERTY() bool bFire = false;
};

// Nothing simulated takes it, so it isn't sent
USTRUCT() struct FWaveInput : public FMatchInput { GENERATED_BODY()  UPROPERTY() int32 Hand = 0; };

USTRUCT() struct FPushed : public FMatchEvent { GENERATED_BODY()  UPROPERTY() float By = 0; };

UCLASS()
class APilot : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Facing = 0;
	UPROPERTY() float Gone = 0;
	UPROPERTY() int32 Shots = 0;
	SIMULATE() void Walk(const FMoveInput& Move) { Gone += Move.Forward();  Send(FPushed{.By = Gone}); }
	SIMULATE(After = Walk) void Shoot(const FAimInput& Aim, const FMoveInput& Move)
	{
		Turn(Move, Aim);
		if (Aim.bFire && !Move.bJump) Shots++;
	}
	SIMULATE() virtual void Act(const FMoveInput& Move, const FAimInput& Aim) { Facing += Move.Direction.X * Aim.Yaw; }
	ON(Pushed) void Push(const FAimInput& Aim, const FPushed& E) { Facing = Aim.Yaw + E.By; }
	void Turn(const FMoveInput& Move, const FAimInput& Aim) { Facing = Aim.Yaw * Move.Forward(); }
};

UCLASS()
class AFastPilot : public APilot
{
	GENERATED_BODY()
public:
	virtual void Act(const FMoveInput& Move, const FAimInput& Aim) override { Facing = Aim.Yaw; }
};
