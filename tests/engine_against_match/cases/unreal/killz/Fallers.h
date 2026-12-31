#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "PurrCharacterMovement.h"
#include "Shapes.h"
#include "Fallers.generated.h"

UENUM()
enum class ESinks : uint8 { No, Set, SetOnce };

// Outlasts one that falls, and has how often it was destroyed
UCLASS()
class AFallsKept : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Gone = 0;
};

// Has a speed, can put itself under Kill Z, and has its end written down
UCLASS()
class AFaller : public ACrate
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) ESinks Sinks = ESinks::No;
	UPROPERTY(EditAnywhere) TObjectPtr<AFallsKept> Kept;
	UPROPERTY() int32 Ticks = 0;

	ON(Spawned) void Throw() { if (!Speed.IsZero()) Body->SetPhysicsLinearVelocity(Speed); }
	ON(Destroyed) void End() { if (IsValid(Kept)) Kept->Gone++; }
	SIMULATE() void Go()
	{
		Ticks++;
		if (Sinks == ESinks::Set && Ticks > 10) SetActorLocation(GetActorLocation() - FVector(0, 0, 20));
		if (Sinks == ESinks::SetOnce && Ticks == 10) SetActorLocation(GetActorLocation() - FVector(0, 0, 1500));
	}
};

// Is put back up the first two times it falls out
UCLASS()
class ABuoy : public AFaller
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Fell = 0;

	virtual void FellOutOfWorld(const class UDamageType& dmgType) override
	{
		Fell++;
		if (Fell < 3) SetActorLocation(GetActorLocation() + FVector(0, 0, 900));
		else Super::FellOutOfWorld(dmgType);
	}
};

// ...in its own way, as a class that derives from one that has it
UCLASS()
class ALastBuoy : public ABuoy
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Said = 0;

	virtual void FellOutOfWorld(const UDamageType& Type) override
	{
		Said++;
		Super::FellOutOfWorld(Type);
	}
};

// Walks one way
UCLASS()
class ALemming : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ALemming()
	{
		Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Capsule->InitCapsuleSize(34, 88);
		Capsule->SetCollisionProfileName(TEXT("Pawn"));
		SetRootComponent(Capsule);
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	SIMULATE() void Walk() { Movement->AddMovementInput(FVector(1, 0, 0)); }
};
