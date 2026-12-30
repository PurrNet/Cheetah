#pragma once

#include "CoreMinimal.h"
#include "PurrCharacterMovement.h"
#include "Zombie.generated.h"

// This machine's own code sets what the match has of who goes around whom, which would change nothing. It may read it
UCLASS()
class AZombie : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	SIMULATE() void Walk() { Movement->AddMovementInput(FVector(1, 0, 0)); }
	virtual void Tick(float DeltaSeconds) override
	{
		Super::Tick(DeltaSeconds);
		bShown = Movement->bUseRVOAvoidance && Movement->AvoidanceGroup.HasGroup(1) && Movement->GetGroupsToAvoidMask() != 0;
		Movement->bUseRVOAvoidance = true;
		Movement->AvoidanceGroup.bGroup1 = true;
		Movement->AvoidanceGroup.SetGroup(1);
		Movement->SetAvoidanceEnabled(true);
	}
	bool bShown = false;
};
