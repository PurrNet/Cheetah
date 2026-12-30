#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Hinged.generated.h"

UCLASS()
class ACargo : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACargo();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};

// Its own hinge holds it to the world, from where it spawned: a motor swings it, a limit stops it and a spring shuts it
UCLASS()
class AHatch : public ACargo
{
	GENERATED_BODY()
public:
	AHatch();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Hinge;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float Angle = 0; // What it reads of its hinge
	UPROPERTY() FVector Pull = FVector::ZeroVector;
	UPROPERTY() FVector Bend = FVector::ZeroVector;
	SIMULATE() void Swing();
};

// A crane, which stands still and picks a crate up: what holds the two is made where they are, and made again
UCLASS()
class AWinch : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AWinch();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Hook;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UPhysicsConstraintComponent>> Holds;
	UPROPERTY() TObjectPtr<ACargo> Crate;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float Highest = 0;
	UPROPERTY() FVector Pull = FVector::ZeroVector; // What it holds the crate by
	UPROPERTY() int32 Snaps = 0;
	SIMULATE() void Work();
	void Grip(UPhysicsConstraintComponent* By, ACargo* What);
	bool IsHeld() const { return Holds.Num() > 0 && !Holds[0]->IsBroken(); }
	ON(ConstraintBroken) void Snapped() { Snaps++; UE_LOG(LogTemp, Display, TEXT("crane: heard it break at %d"), Ticks); }
};

// A lift that slides along its own z to where it's sent, and a head that turns to look, each by a motor of its class's
UCLASS()
class AElevator : public ACargo
{
	GENERATED_BODY()
public:
	AElevator();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Rail;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Ride();
};

UCLASS()
class AGazer : public ACargo
{
	GENERATED_BODY()
public:
	AGazer();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Neck;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Look();
};

// A door that slides in a frame which stands 3 meters off: its motor is as strong as beside it, and as strong on one that
// stands still until it's opened
UCLASS()
class ASash : public ACargo
{
	GENERATED_BODY()
public:
	ASash();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Rail;
	UPROPERTY() TObjectPtr<ACargo> Frame;
	UPROPERTY() bool bOpens = false;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float From = 0;
	UPROPERTY() float Farthest = 0;
	SIMULATE() void Slide();
};

// A rope as an Actor of its own, which holds a crate to a hook until it's destroyed: in the very tick it's tied again, for one
UCLASS()
class ARope : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ARope();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Hold;
	UPROPERTY() TObjectPtr<ACargo> Hook;
	UPROPERTY() TObjectPtr<ACargo> Crate;
	UPROPERTY() bool bAgain = false;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Hang();
	void Tie() { Hold->SetConstrainedComponents(Crate->Box, NAME_None, Hook->Box, NAME_None); }
	ON(Destroyed) void Cut() { UE_LOG(LogTemp, Display, TEXT("rope: cut")); }
};

// What says where the crate is, whose rope is gone by then
UCLASS()
class ALantern : public ACargo
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Hangs();
};

// What spawns a hatch, whose hinge holds it from where that is
UCLASS()
class AJoiner : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AHatch> Made;
	ON(Spawned) void Make() { Made = Match::Spawn<AHatch>(GetActorLocation(), GetActorRotation()); }
};
