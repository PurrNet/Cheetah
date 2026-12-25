#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrWheel.h"
#include "Car.generated.h"

// What this machine's own code can't change of a wheel, and what it may read
UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACar() { FrontLeft->WheelRadius = 40; }
	UPROPERTY() TObjectPtr<UPurrWheelComponent> FrontLeft;
	UPROPERTY() TArray<TObjectPtr<UPurrWheelComponent>> Rear;
	UPROPERTY() float Slip = 0;
	SIMULATE() void Drive() { FrontLeft->SetSteerAngle(10); }
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void Steer(UPurrWheelComponent* Wheel) { Wheel->SetSteerAngle(20); }
};
