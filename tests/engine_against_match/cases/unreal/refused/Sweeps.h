#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "Sweeps.generated.h"

// Moves itself with bSweep on, so that it stops at what's in its way
UCLASS()
class ASweeper : public ACrate
{
	GENERATED_BODY()
public:
	ASweeper() { Body->Type = EPurrBodyType::Kinematic; }
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY() bool bHit = false;
	UPROPERTY() float HitTime = 0;
	UPROPERTY() FVector HitNormal = FVector(0, 0, 0);
	SIMULATE() void Go()
	{
		FHitResult Hit;
		SetActorLocation(GetActorLocation() + Speed * Match::DeltaTime(), true, &Hit);
		bHit = Hit.bBlockingHit;
		HitTime = Hit.Time;
		HitNormal = Hit.ImpactNormal;
	}
};
