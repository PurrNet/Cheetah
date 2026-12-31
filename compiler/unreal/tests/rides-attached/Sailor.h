#pragma once

#include "PurrCharacterMovement.h"
#include "Sailor.generated.h"

// Whoever stands on a deck goes with the ship it's attached to, whichever of the two the tick has first
UCLASS()
class ASailor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;

	SIMULATE() void Think()
	{
		if (Match::Tick() % 15 != 0) return;
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d: %.1f %.1f %.1f, %.0f a second, %d"), Lane, At.X, At.Y, At.Z, Movement->Velocity.Size2D(), Movement->IsMovingOnGround());
	}
};

UCLASS()
class ADeck : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AActor> Ship;

	SIMULATE() void Moor()
	{
		if (Match::Tick() == 1) AttachToActor(Ship, FAttachmentTransformRules::KeepWorldTransform);
	}
};

// It goes from tick 20 to 79, and is still from then on
UCLASS()
class AShip : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Speed;

	SIMULATE() void Go()
	{
		if (Match::Tick() >= 20 && Match::Tick() < 80) AddActorWorldOffset(Speed * Match::DeltaTime());
	}
};

// The same, moved once every sailor has
UCLASS()
class ALateShip : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Speed;

	SIMULATE(After = Stages::Tick) void Go()
	{
		if (Match::Tick() >= 20 && Match::Tick() < 80) AddActorWorldOffset(Speed * Match::DeltaTime());
	}
};
