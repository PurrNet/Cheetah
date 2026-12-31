#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "Tops.generated.h"

UENUM()
enum class ETop : uint8 { Nothing, Degrees, Radians, MoreDegrees, MoreRadians };

// A box that spins as fast as it may. At its tenth tick it's given another Max Angular Velocity
UCLASS()
class ATop : public ACrate
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Spin = FVector(0, 0, 0); // In degrees, once as it starts or with bAlways each tick
	UPROPERTY(EditAnywhere) bool bAlways = false;
	UPROPERTY(EditAnywhere) FVector Torque = FVector(0, 0, 0); // An acceleration, each tick
	UPROPERTY(EditAnywhere) ETop Sets = ETop::Nothing;
	UPROPERTY(EditAnywhere) float To = 0;
	UPROPERTY() FVector Turns = FVector(0, 0, 0);
	UPROPERTY() float May = 0;
	UPROPERTY() int32 Ticks = 0;

	ON(Spawned) void Begin() { Body->SetPhysicsAngularVelocityInDegrees(Spin); }
	SIMULATE() void Go()
	{
		Ticks++;
		Turns = Body->GetPhysicsAngularVelocityInDegrees();
		if (bAlways) Body->SetPhysicsAngularVelocityInDegrees(Spin);
		if (!Torque.IsZero()) Body->AddTorqueInDegrees(Torque, true);
		if (Ticks == 10)
		{
			if (Sets == ETop::Degrees) Body->SetPhysicsMaxAngularVelocityInDegrees(To);
			if (Sets == ETop::Radians) Body->SetPhysicsMaxAngularVelocityInRadians(To);
			if (Sets == ETop::MoreDegrees) Body->SetPhysicsMaxAngularVelocityInDegrees(To, true);
			if (Sets == ETop::MoreRadians) Body->SetPhysicsMaxAngularVelocityInRadians(To, true);
		}
		May = Body->GetMaxAngularVelocityInRadians();
	}
};

// One that code turns, by as much each tick
UCLASS()
class ATurned : public ACrate
{
	GENERATED_BODY()
public:
	ATurned() { Body->Type = EPurrBodyType::Kinematic; }
	UPROPERTY(EditAnywhere) float Each = 0;
	UPROPERTY() float At = 0;
	SIMULATE() void Go()
	{
		At += Each;
		SetActorRotation(FRotator(0, At, 0));
	}
};
