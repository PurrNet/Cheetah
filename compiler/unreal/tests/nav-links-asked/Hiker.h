#pragma once

#include "CoreMinimal.h"
#include "PurrPathFollowing.h"
#include "Hiker.generated.h"

/** Goes over what the level links, with no word of links itself. */
UCLASS()
class AHiker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AHiker();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() FVector Goal = FVector::ZeroVector;

	SIMULATE() void Think();
	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move);
};
