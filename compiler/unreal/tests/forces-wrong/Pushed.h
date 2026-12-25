#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Pushed.generated.h"

UCLASS()
class APushed : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() bool bSpeeds = false;
	SIMULATE() void Pushes()
	{
		Body->AddRadialImpulse(GetActorLocation(), 400, 2000);
		Body->AddRadialImpulse(GetActorLocation(), 400, 2000, bSpeeds ? RIF_Linear : RIF_Constant);
		Body->AddForceAtLocation(FVector(0, 0, 100));
	}
};
