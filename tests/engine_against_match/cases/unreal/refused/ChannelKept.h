#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "ChannelKept.generated.h"

// A line trace on a channel that a variable has
UCLASS()
class AChannelKept : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TEnumAsByte<ECollisionChannel> Channel = ECC_Visibility;
	UPROPERTY() float Far = 0;
	SIMULATE() void Look()
	{
		FHitResult Hit;
		Far = Match::LineTrace(Hit, GetActorLocation(), GetActorLocation() + FVector(1000, 0, 0), this, Channel) ? Hit.Distance : -1;
	}
};
