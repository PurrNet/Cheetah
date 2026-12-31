#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Places.generated.h"

UENUM()
enum class EMove : uint8
{
	None, Location, Rotation, Scale, Transform, RelativeLocation, RelativeRotation, RelativeScale, RelativeTransform, WorldOffset, LocalOffset, WorldTurn, LocalTurn, Both
};

// Everything an Actor's own code reads of where it is, and one way of the many to move it
UCLASS()
class AMover : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AMover() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }

	UPROPERTY(EditAnywhere) EMove Move = EMove::None;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector At = FVector(0, 0, 0);
	UPROPERTY() FRotator Turn = FRotator(0, 0, 0);
	UPROPERTY() FVector Size = FVector(0, 0, 0);
	UPROPERTY() FVector OnAt = FVector(0, 0, 0);
	UPROPERTY() FRotator OnTurn = FRotator(0, 0, 0);
	UPROPERTY() FVector OnSize = FVector(0, 0, 0);
	UPROPERTY() FVector Ahead = FVector(0, 0, 0);
	UPROPERTY() FVector Above = FVector(0, 0, 0);
	UPROPERTY() FVector Inside = FVector(0, 0, 0); // A point a way off, as this has it
	UPROPERTY() FVector Out = FVector(0, 0, 0);    // ...and one of its own, as the level has it

	SIMULATE() void Go()
	{
		Ticks++;
		const FVector By = FVector(10, 20, 30);
		const FRotator Round = FRotator(10, 20, 30);
		if (Ticks == 3)
		{
			if (Move == EMove::Location) SetActorLocation(GetActorLocation() + By);
			if (Move == EMove::Rotation) SetActorRotation(Round);
			if (Move == EMove::Scale) SetActorScale3D(FVector(2, 1, 0.5f));
			if (Move == EMove::Transform) SetActorTransform(FTransform(Round, GetActorLocation() + By, FVector(2, 1, 0.5f)));
			if (Move == EMove::RelativeLocation) SetActorRelativeLocation(By);
			if (Move == EMove::RelativeRotation) SetActorRelativeRotation(Round);
			if (Move == EMove::RelativeScale) SetActorRelativeScale3D(FVector(2, 1, 0.5f));
			if (Move == EMove::RelativeTransform) SetActorRelativeTransform(FTransform(Round, By, FVector(2, 1, 0.5f)));
			if (Move == EMove::Both) SetActorLocationAndRotation(GetActorLocation() + By, Round);
		}
		if (Move == EMove::WorldOffset) AddActorWorldOffset(FVector(1, 2, 3));
		if (Move == EMove::LocalOffset) AddActorLocalOffset(FVector(1, 2, 3));
		if (Move == EMove::WorldTurn) AddActorWorldRotation(FRotator(1, 2, 3));
		if (Move == EMove::LocalTurn) AddActorLocalRotation(FRotator(1, 2, 3));
		Look();
	}
	void Look()
	{
		At = GetActorLocation();
		Turn = GetActorRotation();
		Size = GetActorScale3D();
		OnAt = GetRootComponent()->GetRelativeLocation();
		OnTurn = GetRootComponent()->GetRelativeRotation();
		OnSize = GetRootComponent()->GetRelativeScale3D();
		Ahead = GetActorForwardVector() * 100;
		Above = GetActorUpVector() * 100;
		Inside = GetActorTransform().InverseTransformPosition(At + FVector(100, 50, 25));
		Out = GetActorTransform().TransformPosition(FVector(100, 50, 25)) - At;
	}
};

// Goes to and fro on what it's attached to, turning back once it's where it was to go, to the last digit
UCLASS()
class AShuttle : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AShuttle() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }

	UPROPERTY() FVector Home = FVector(0, 0, 0);
	UPROPERTY() FVector Goal = FVector(0, 0, 0);
	UPROPERTY() FVector OnAt = FVector(0, 0, 0);
	UPROPERTY() int32 Turns = 0;
	UPROPERTY() int32 Sized = 0;

	SIMULATE() void Go()
	{
		if (Goal == FVector(0, 0, 0))
		{
			Home = GetRootComponent()->GetRelativeLocation();
			Goal = Home + FVector(3.3f, 7.7f, 1.1f);
			SetActorRelativeScale3D(FVector(1.1f, 0.7f, 1.3f));
		}
		SetActorRelativeLocation(FMath::VInterpConstantTo(GetRootComponent()->GetRelativeLocation(), Goal, Match::DeltaTime(), 30));
		OnAt = GetRootComponent()->GetRelativeLocation();
		if (GetRootComponent()->GetRelativeScale3D() == FVector(1.1f, 0.7f, 1.3f)) Sized++;
		if (OnAt != Goal) return;
		Turns++;
		Goal = Goal == Home ? Home + FVector(3.3f, 7.7f, 1.1f) : Home;
	}
};

// Goes round, up and wider: what's on it is carried
UCLASS()
class ACarrier : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACarrier() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }

	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FRotator Spin = FRotator(0, 0, 0);
	UPROPERTY(EditAnywhere) float Grows = 0;

	SIMULATE() void Carry()
	{
		AddActorWorldOffset(Speed * Match::DeltaTime());
		AddActorWorldRotation(Spin * Match::DeltaTime());
		if (Grows != 0) SetActorScale3D(GetActorScale3D() + FVector(Grows, Grows, Grows) * Match::DeltaTime());
	}
};

UENUM()
enum class EHold : uint8 { KeepWorld, KeepRelative, Snap, SnapNotScale };

// Gets on another at a tick, and off at another
UCLASS()
class ARider : public AMover
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACarrier> Seat;
	UPROPERTY(EditAnywhere) EHold On = EHold::KeepWorld;
	UPROPERTY(EditAnywhere) EHold Off = EHold::KeepWorld;
	UPROPERTY(EditAnywhere) int32 OffAt = 30;
	UPROPERTY() bool bOn = false;

	SIMULATE() void Ride()
	{
		if (Ticks == 10)
		{
			if (On == EHold::KeepWorld) AttachToActor(Seat, FAttachmentTransformRules::KeepWorldTransform);
			if (On == EHold::KeepRelative) AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform);
			if (On == EHold::Snap) AttachToActor(Seat, FAttachmentTransformRules::SnapToTargetIncludingScale);
			if (On == EHold::SnapNotScale) AttachToActor(Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
		else if (Ticks == OffAt)
		{
			if (Off == EHold::KeepWorld) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			else DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
		}
	}
	SIMULATE() void Know() { bOn = Ticks != 10 && Ticks != OffAt && GetAttachParentActor() != nullptr; }
};
