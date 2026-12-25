#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Pushed.generated.h"

// Forces under the match's time scale: each tick's is for its scaled time, so a slowed match has the speed its own time
// makes, and a paused one gathers none. 100 cm/s and 1 rad/s more each second of the match
UCLASS()
class ASlowed : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASlowed();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;

	SIMULATE() void Set()
	{
		if (Match::Tick() == 20) Match::SetTimeScale(0.5f);
		if (Match::Tick() == 60) Match::SetTimeScale(0);
		if (Match::Tick() == 100) Match::SetTimeScale(1);
	}
	SIMULATE(After = ASlowed::Set) void Push()
	{
		Body->AddForce(FVector(1000, 0, 0));
		Body->AddForceAtLocation(FVector(1000, 0, 0), GetActorLocation());
		Body->AddTorqueInRadians(FVector(0, 0, 1), true);
	}
	SIMULATE(After = Stages::Physics) void Say()
	{
		if (Match::Tick() % 20 != 0) return;
		UE_LOG(LogTemp, Display, TEXT("%d: %.3f s, going %.2f, turning %.3f"), Match::Tick(), Match::FixedTime(), Body->GetPhysicsLinearVelocity().X, Body->GetPhysicsAngularVelocityInRadians().Z);
	}
};
