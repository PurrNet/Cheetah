#pragma once
#include "Simulated.h"

// ...and what of it is called, on this machine
UCLASS()
class ANetworked : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 3;

	SIMULATE() void Move() { Hp--; }

	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		SetReplicates(true);
		SetActorEnableCollision(false);
	}
	virtual void Tick(float DeltaSeconds) override { SetActorEnableCollision(Hp > 0); }
};
