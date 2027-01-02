#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "Shown.generated.h"

// What this machine runs changes nothing of a component the match has. Of one it hasn't, it may do as it likes
UCLASS()
class AShip : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) UBoxComponent* Shield;
	UPROPERTY(VisibleAnywhere) UBoxComponent* Hull;
	UPROPERTY() bool bUp = false;
	SIMULATE() void Step() { Shield->SetCollisionEnabled(bUp ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision); }
	SIMULATE() void Hide() { Shield->SetGenerateOverlapEvents(bUp); }
	virtual void Tick(float DeltaTime) override
	{
		Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shield->SetHiddenInGame(!bUp);
		Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Hull->SetGenerateOverlapEvents(Shield->GetGenerateOverlapEvents());
		Shield->SetGenerateOverlapEvents(false);
	}
	virtual void BeginPlay() override { this->Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
};
