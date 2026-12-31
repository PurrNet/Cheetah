#pragma once

#include "PurrCharacterMovement.h"
#include "Rider.generated.h"

// Whoever stands on what moves goes with it, whichever of the two the tick has first: a rider's numbers are those of the one
// beside it, whose lift moves before it (Lane, and Lane + 1)
UCLASS()
class ARider : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() int32 JumpAt = -1;

	SIMULATE() void Think()
	{
		if (Match::Tick() == JumpAt) Movement->Jump();
		if (Match::Tick() % 15 != 0) return;
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d: %.1f %.1f %.1f, %.0f a second, %d"), Lane, At.X, At.Y, At.Z, Movement->Velocity.Size2D(), Movement->IsMovingOnGround());
	}
};

// A movement of a game's own, which goes where Match::FloorMotion says
UCLASS()
class AStander : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() float Asked = 0;

	SIMULATE() void Stand()
	{
		const FVector Goes = Match::FloorMotion();
		Asked += Match::FloorMotion().X; // Asked again in a tick, it says the same
		Match::MoveCapsule(FVector(Goes.X, Goes.Y, 0), 0);
		AddActorWorldOffset(FVector(0, 0, Goes.Z));
		if (Match::Tick() % 15 != 0) return;
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d: %.1f %.1f %.1f, asked %.1f"), Lane, At.X, At.Y, At.Z, Asked);
	}
};

// What they ride: it goes from tick 20 to 79, and is still from then on
UCLASS()
class ALift : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Speed;
	UPROPERTY() float Turns = 0;

	SIMULATE() void Go()
	{
		if (Match::Tick() < 20 || Match::Tick() >= 80) return;
		AddActorWorldOffset(Speed * Match::DeltaTime());
		if (Turns != 0) AddActorWorldRotation(FRotator(0, Turns * Match::DeltaTime(), 0));
	}
};

// The same, moved once every rider has
UCLASS()
class ALateLift : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Speed;
	UPROPERTY() float Turns = 0;

	SIMULATE(After = Stages::Tick) void Go()
	{
		if (Match::Tick() < 20 || Match::Tick() >= 80) return;
		AddActorWorldOffset(Speed * Match::DeltaTime());
		if (Turns != 0) AddActorWorldRotation(FRotator(0, Turns * Match::DeltaTime(), 0));
	}
};

// One with a movement of its own that derives from the plugin's
UCLASS()
class USlowMovement : public UPurrCharacterMovement
{
	GENERATED_BODY()
protected:
	virtual FVector NextVelocity(FVector Now, FVector Acceleration, float MaxSpeed, float Friction, float Braking) const override
	{
		return Super::NextVelocity(Now, Acceleration, MaxSpeed * 0.5f, Friction, Braking);
	}
};
