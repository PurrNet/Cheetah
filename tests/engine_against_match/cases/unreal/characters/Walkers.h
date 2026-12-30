#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "PurrBody.h"
#include "PurrCharacterMovement.h"
#include "Simulated.h"
#include "Walkers.generated.h"

UENUM()
enum class EDoes : uint8 { None, Jumps, JumpsHeld, JumpsTwice, Hops, Mashes, Crouches, CrouchesUnder, Launched, LaunchedOver, Stops, StopsDead, TurnsBack, Halfway, Circles, Teleports, JumpsAndSteers };

// Walks a way for as long as it's told, and does something at the thirtieth tick
UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AWalker()
	{
		Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Capsule->InitCapsuleSize(34, 88);
		Capsule->SetCollisionProfileName(TEXT("Pawn"));
		SetRootComponent(Capsule);
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(EditAnywhere) FVector Way = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) EDoes Does = EDoes::None;
	UPROPERTY(EditAnywhere) int32 WalksFrom = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Goes = FVector(0, 0, 0);
	UPROPERTY() bool bGrounded = false;
	UPROPERTY() bool bCrouches = false;
	UPROPERTY() int32 Landings = 0; // Once it has stood a while
	UPROPERTY() int32 AllLandings = 0;

	SIMULATE() void Walk()
	{
		Ticks++;
		Goes = Movement->Velocity;
		bGrounded = Movement->IsMovingOnGround();
		bCrouches = Movement->IsCrouching();
		FVector Now = Way;
		if (Ticks <= WalksFrom) Now = FVector(0, 0, 0);
		if (Does == EDoes::Stops && Ticks >= 30) Now = FVector(0, 0, 0);
		if (Does == EDoes::TurnsBack && Ticks >= 30) Now = Way * -1 + FVector(0, 0.1f, 0); // Not by 180 degrees: it may turn either way then
		if (Does == EDoes::Halfway && Ticks >= 30) Now = Way * 0.5f;
		if (Does == EDoes::Circles && Ticks > WalksFrom) Now = FVector(FMath::Cos(Ticks * 0.05f), FMath::Sin(Ticks * 0.05f), 0);
		if (Does == EDoes::JumpsAndSteers && Ticks >= 30) Now = FVector(0, 1, 0);
		if (!Now.IsZero()) Movement->AddMovementInput(Now);
		if (Ticks == 30)
		{
			if (Does == EDoes::Jumps || Does == EDoes::JumpsTwice || Does == EDoes::JumpsAndSteers) Movement->Jump();
			if (Does == EDoes::Launched) Movement->Launch(FVector(300, 200, 500));
			if (Does == EDoes::LaunchedOver) Movement->Launch(FVector(0, 300, 500), true, true);
			if (Does == EDoes::StopsDead) Movement->StopMovement();
			if (Does == EDoes::Teleports) SetActorLocation(GetActorLocation() + FVector(0, 300, 100), false, nullptr, ETeleportType::TeleportPhysics);
			if (Does == EDoes::Crouches || Does == EDoes::CrouchesUnder) Movement->Crouch();
		}
		if (Does == EDoes::JumpsTwice && Ticks == 45) Movement->Jump();
		if (Does == EDoes::JumpsHeld && Ticks >= 30 && Ticks < 60) Movement->Jump();
		if (Does == EDoes::Hops && Ticks > WalksFrom) Movement->Jump();
		if (Does == EDoes::Mashes && Ticks > WalksFrom && Ticks % 6 == 0) Movement->Jump();
		if (Does == EDoes::Crouches && Ticks == 60) Movement->UnCrouch();
		if (Does == EDoes::CrouchesUnder && Ticks == 80) Movement->UnCrouch();
	}
	ON(Landed) void Land(const FLanded& By)
	{
		AllLandings++;
		if (Ticks > 10) Landings++;
	}
};

// Goes to and fro, or round, and carries who stands on it
UCLASS()
class AFerry : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFerry()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(200, 200, 20));
		Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Type = EPurrBodyType::Kinematic;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FRotator Spin = FRotator(0, 0, 0);
	UPROPERTY(EditAnywhere) int32 BackAt = 90;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks <= 10) return; // Till they stand on it
		SetActorLocationAndRotation(GetActorLocation() + Speed * (Ticks > BackAt ? -Match::DeltaTime() : Match::DeltaTime()), GetActorRotation() + Spin * Match::DeltaTime());
	}
};

// A crate they push
UCLASS()
class AFreight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFreight()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(50, 50, 50));
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 50;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};
