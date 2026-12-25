#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "Shown.generated.h"

// What this machine shows a constraint of the match's as: it reads one, and changes none
UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) UPhysicsConstraintComponent* Hinge;
	UPROPERTY() AShown* Other;
	SIMULATE() void Turn() { Hinge->SetAngularVelocityTarget(FVector(1, 0, 0)); }
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	UFUNCTION() void Snaps(int32 ConstraintIndex) {}
};
