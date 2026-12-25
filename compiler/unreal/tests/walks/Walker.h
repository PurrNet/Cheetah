#pragma once

#include "PurrCharacterMovement.h"
#include "Walker.generated.h"

// Walks by the plugin's own component, which is simulated C++ as this is (--library)
UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() FVector Way;
	UPROPERTY() int32 JumpAt = -1;
	UPROPERTY() int32 StopAt = 1000;
	UPROPERTY() int32 CrouchAt = -1;
	UPROPERTY() int32 StandAt = -1;
	UPROPERTY() bool bLow = false;
	UPROPERTY() int32 HoldUntil = -1;  // Jump is held from JumpAt to here
	UPROPERTY() int32 JumpAgainAt = -1; // and pressed again here
	UPROPERTY() float Top = 0;

	SIMULATE() void Think()
	{
		if (Match::Tick() >= 10 && Match::Tick() < StopAt) Movement->AddMovementInput(Way);
		if (Match::Tick() == JumpAt || (Match::Tick() > JumpAt && Match::Tick() <= HoldUntil) || Match::Tick() == JumpAgainAt) Movement->Jump();
		if (JumpAt >= 0 && Match::Tick() >= JumpAt) Top = FMath::Max(Top, GetActorLocation().Z);
		if (JumpAgainAt >= 0 && Match::Tick() == JumpAgainAt + 1) UE_LOG(LogTemp, Display, TEXT("%d has jumped %d times"), Lane, Movement->JumpCurrentCount);
		if (Match::Tick() == CrouchAt) Movement->Crouch();
		if (Match::Tick() == StandAt) Movement->UnCrouch();
		if (Movement->IsCrouching() != bLow)
		{
			bLow = Movement->IsCrouching();
			UE_LOG(LogTemp, Display, TEXT("%d %s at %.0f, at tick %d"), Lane, bLow ? TEXT("crouches") : TEXT("stands"), GetActorLocation().X, Match::Tick());
		}
		if (Match::Tick() % 30 == 0) Say();
	}
	ON(Landed) void Land(const FLanded& Landed)
	{
		UE_LOG(LogTemp, Display, TEXT("%d lands at %.0f, at tick %d"), Lane, Landed.Speed, Match::Tick());
		if (Lane >= 12 && Top > 0) UE_LOG(LogTemp, Display, TEXT("%d went up to %.1f, and may jump again: %d"), Lane, Top, Movement->JumpCurrentCount == 0);
	}
	void Say()
	{
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d: %.0f %.0f %.1f, %.0f a second, %d"), Lane, At.X, At.Y, At.Z, Movement->Velocity.Size2D(), Movement->IsMovingOnGround());
	}
	UPROPERTY() int32 Lane = 0;
};

// What a walker pushes, or stands on the end of
UCLASS()
class APushedCrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lane = 0;

	SIMULATE() void See()
	{
		if (Match::Tick() % 60 != 0) return;
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d has a crate at %.0f %.0f %.0f, tilted %.0f"), Lane, At.X, At.Y, At.Z, FMath::RadiansToDegrees(FMath::Acos(GetActorUpVector().Z)));
	}
};

// What others ride: it goes from tick 20 on, and back from BackAt
UCLASS()
class ARide : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Speed;
	UPROPERTY() float Turns = 0;
	UPROPERTY() int32 BackAt = 1000;

	SIMULATE() void Go()
	{
		if (Match::Tick() < 20) return;
		AddActorWorldOffset(Speed * Match::DeltaTime() * (Match::Tick() < BackAt ? 1.0f : -1.0f));
		if (Turns != 0) AddActorWorldRotation(FRotator(0, Turns * Match::DeltaTime(), 0));
	}
};
