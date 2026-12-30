// Use RVOAvoidance that no code names: a class's Details have it ticked, so the editor asks for it (--avoidance)
#pragma once

#include "CoreMinimal.h"
#include "PurrCharacterMovement.h"
#include "Zombie.generated.h"

UCLASS()
class AZombie : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() float Way = 1;
	UPROPERTY() float Aside = 0;

	SIMULATE() void Walk()
	{
		Movement->AddMovementInput(FVector(Way, 0, 0));
		Aside = FMath::Max(Aside, FMath::Abs(GetActorLocation().Y));
		if (Match::Tick() == 100) UE_LOG(LogTemp, Display, TEXT("%.0f went %.0f aside"), Way, Aside);
	}
};
