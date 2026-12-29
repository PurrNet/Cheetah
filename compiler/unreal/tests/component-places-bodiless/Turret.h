#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Simulated.h"
#include "Turret.generated.h"

// A match with no bodies has its components' places, a mesh's too, and still none
UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Barrel;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Muzzle;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step()
	{
		if (Barrel) Barrel->AddRelativeRotation(FRotator(0, 45, 0));
		if (++Ticks > 2) return;
		const FVector At = Muzzle->GetComponentLocation();
		UE_LOG(LogTemp, Display, TEXT("its muzzle is at %.1f %.1f %.1f"), At.X, At.Y, At.Z);
	}
};
