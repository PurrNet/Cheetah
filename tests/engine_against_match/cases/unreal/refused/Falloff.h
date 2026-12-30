#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "Falloff.generated.h"

// A blast whose falloff is chosen as it goes off
UCLASS()
class AFalloff : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACrate> On;
	UPROPERTY(EditAnywhere) bool bLinear = false;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 5) On->Body->AddRadialImpulse(FVector(0, 0, 0), 500000, 4000, bLinear ? RIF_Linear : RIF_Constant);
	}
};
