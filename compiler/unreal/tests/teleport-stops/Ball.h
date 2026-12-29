#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Ball.generated.h"

// A ball put back where it began and stopped, the body asked for after the jump, by a later line and by a method called
UCLASS()
class ABall : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) UPurrBodyComponent* Body;
	UPROPERTY() FVector Home = FVector::ZeroVector;
	UPROPERTY() int32 Ticks = 0;

	void Stop() { Body->SetPhysicsLinearVelocity(FVector::ZeroVector); }

	SIMULATE() void PutBack()
	{
		if (Ticks++ != 5) return;
		TeleportTo(Home, FRotator::ZeroRotator);
		Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
	}
	SIMULATE() void PutBackAgain()
	{
		if (Ticks != 9) return;
		TeleportTo(Home, FRotator::ZeroRotator);
		Stop();
	}
	SIMULATE() void PutUp()
	{
		if (Ticks == 12) TeleportTo(FVector(0, 0, 500), FRotator::ZeroRotator);
	}
};
