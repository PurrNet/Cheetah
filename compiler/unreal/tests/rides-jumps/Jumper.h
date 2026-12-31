#pragma once

#include "PurrCharacterMovement.h"
#include "Jumper.generated.h"

// Whoever stands on a deck that's put somewhere at once is put there with it, whichever of the two the tick has first
UCLASS()
class APassenger : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;

	SIMULATE(After = Stages::Physics) void Say()
	{
		const int32 Now = Match::Tick();
		if (Now != 38 && (Now < 40 || Now > 42) && Now != 60) return;
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d: %.1f %.1f %.1f, %.0f a second, %d"), Lane, At.X, At.Y, At.Z, Movement->Velocity.Size2D(), Movement->IsMovingOnGround());
	}
};

UCLASS()
class ARaft : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AActor> Truck;
	UPROPERTY() int32 Way = 0;

	void Jump()
	{
		const int32 Now = Match::Tick();
		if (Now == 1 && Way == 2) AttachToActor(Truck, FAttachmentTransformRules::KeepWorldTransform);
		if (Now != 40) return;
		if (Way == 0) TeleportTo(GetActorLocation() + FVector(300, 0, 0), GetActorRotation());
		if (Way == 1) AttachToActor(Truck, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		if (Way == 2) DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
	}
};

UCLASS()
class AEarlyRaft : public ARaft
{
	GENERATED_BODY()
public:
	SIMULATE() void Go() { Jump(); }
};

// The same, moved once every passenger has
UCLASS()
class ALateRaft : public ARaft
{
	GENERATED_BODY()
public:
	SIMULATE(After = Stages::Tick) void Go() { Jump(); }
};
