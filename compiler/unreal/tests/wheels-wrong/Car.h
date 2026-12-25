#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrWheel.h"
#include "Car.generated.h"

UCLASS()
class UFrontWheel : public UPurrWheelComponent
{
	GENERATED_BODY()
};

// What a wheel hasn't, or can't be
UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrWheelComponent> FrontLeft;
	UPROPERTY() TArray<UPurrWheelComponent*> Rear;
	UPROPERTY() TObjectPtr<ACar> Other;
	UPROPERTY() float Slip = 0;
	SIMULATE() void Drive();
	void Roll(TSubclassOf<UPurrWheelComponent> Class);
};
