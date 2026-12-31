#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Top.generated.h"

// How fast a body spins at most: what the project says, or its own once its Details or code say another
UCLASS()
class ATop : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATop();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Which = 0;
	UPROPERTY() TObjectPtr<ATop> Next;

	SIMULATE() void Spin()
	{
		Body->SetPhysicsAngularVelocityInRadians(FVector(0, 0, 400));
		if (Match::Tick() != 10 || Which == 0) return;
		if (Which == 1) Body->SetPhysicsMaxAngularVelocityInDegrees(720);
		if (Which == 2) Body->SetPhysicsMaxAngularVelocityInRadians(10, true);
		if (Which == 3) Body->SetPhysicsMaxAngularVelocityInDegrees(-180, Next != nullptr);
		if (Next) Next->Body->SetPhysicsMaxAngularVelocityInDegrees(90, Which == 3);
	}
	SIMULATE(After = Stages::Physics) void Say()
	{
		if (Match::Tick() != 5 && Match::Tick() != 15) return;
		UE_LOG(LogTemp, Display, TEXT("%d at %d: turning %.3f of %.3f"), Which, Match::Tick(), Body->GetPhysicsAngularVelocityInRadians().Z, Body->GetMaxAngularVelocityInRadians());
	}
};
