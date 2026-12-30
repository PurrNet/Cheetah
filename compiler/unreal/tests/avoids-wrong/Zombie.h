#pragma once

#include "CoreMinimal.h"
#include "PurrCharacterMovement.h"
#include "Zombie.generated.h"

// Unreal's other ways to go around others, and what the Purr Character Movement hasn't of its Character Movement's
UCLASS()
class AZombie : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCrowdFollowingComponent> Crowd;
	UPROPERTY() TObjectPtr<ADetourCrowdAIController> Boss;
	UPROPERTY() TObjectPtr<AZombie> Other;
	UPROPERTY() FNavAvoidanceMask Groups;

	SIMULATE() void Walk()
	{
		Crowd->SetCrowdSeparation(true);
		Crowd->SetCrowdAvoidanceQuality(ECrowdAvoidanceQuality::High);
		Movement->bUseRVOPostProcess = true;
		Movement->AvoidanceLockVelocity = FVector(100, 0, 0);
		Movement->AvoidanceLockTimer = 1;
		Movement->SetRVOAvoidanceWeight(0.2f);
		Movement->SetAvoidanceGroup(2);
		Movement->SetGroupsToAvoid(2);
		Movement->SetGroupsToIgnore(2);
		Movement->SetAvoidanceVelocityLock(GetWorld()->GetAvoidanceManager(), 1);
		if (Movement->AvoidanceUID > 0) return;
		const float Far = Movement->GetRVOAvoidanceConsiderationRadius();
		Movement->AvoidanceGroup = 2;
		Movement->AvoidanceGroup.bGroup32 = true;
		Movement->AvoidanceGroup.AddGroup(2);
		Movement->AvoidanceGroup.bGroup1++;
		Groups = FNavAvoidanceMask(3);
		Movement->SetAvoidanceEnabled(1, 2);
	}
	SIMULATE() void Turn()
	{
		SetCrowdSeparation(true);
		SetAvoidanceEnabled(true);
		bUseRVOAvoidance = true;
		Other->AvoidanceWeight = 1;
	}
};
