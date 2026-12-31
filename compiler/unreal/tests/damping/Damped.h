#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Damped.generated.h"

// Damping slows a body once a step, after what the step adds, as Unreal's does: a fall, a throw with a spin, and a steady push
UCLASS()
class ADamped : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ADamped();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Which = 0;

	SIMULATE() void Push()
	{
		if (Match::Tick() == 0)
		{
			Body->SetLinearDamping(6);
			Body->SetAngularDamping(3);
		}
		if (Which == 1 && Match::Tick() == 1)
		{
			Body->SetPhysicsLinearVelocity(FVector(600, 0, 0));
			Body->SetPhysicsAngularVelocityInRadians(FVector(0, 0, 3));
		}
		if (Which == 2 && Match::Tick() > 0) Body->AddForce(FVector(1200, 0, 0), true);
	}
	SIMULATE(After = Stages::Physics) void Say()
	{
		if (Match::Tick() % 30 != 0 || Match::Tick() == 0) return;
		const FVector Goes = Body->GetPhysicsLinearVelocity();
		UE_LOG(LogTemp, Display, TEXT("%d after %d: going %.2f, falling %.2f, turning %.3f"), Which, Match::Tick(), Goes.X, -Goes.Z, Body->GetPhysicsAngularVelocityInRadians().Z);
	}
};
