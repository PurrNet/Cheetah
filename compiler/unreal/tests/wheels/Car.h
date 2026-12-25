#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "PurrWheel.h"
#include "Car.generated.h"

// A class of the project's that only sets what its wheels are made with, which a pointer names as any wheel
UCLASS()
class UFrontWheel : public UPurrWheelComponent
{
	GENERATED_BODY()
public:
	UFrontWheel();
};

UENUM()
enum class EGear : uint8 { Park, Drive, Turn, Stop };

// A wheel's whole surface, on a car that drives itself
UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACar();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UFrontWheel> FrontLeft;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UFrontWheel> FrontRight;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UPurrWheelComponent>> Rear;
	UPROPERTY() TMap<TObjectPtr<UPurrWheelComponent>, float> Worn;
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Loose;
	UPROPERTY() EGear Gear = EGear::Park;
	UPROPERTY() float Slip = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY(EditAnywhere) bool bQuiet = false;

	SIMULATE() void Drive();
	SIMULATE(After = Stages::Physics) void Wear();
	ON(EarlySpawned) void Tune();
	COMMAND(WithOwnership) void Unbolt(UPurrWheelComponent* Wheel) { Loose = Wheel; }
	VIEW_CALL() UFUNCTION() void Skid(UPurrWheelComponent* Wheel, float How);
	void Push(UPurrWheelComponent* Wheel, float Torque) { Wheel->SetDriveTorque(Torque); }
	float Load() const;
	virtual void Tick(float DeltaSeconds) override;
	float ShownRPM = 0, Skids = 0; // This machine's
	int32 FramesDown = 0;
	TWeakObjectPtr<UPurrWheelComponent> Skidded;
};

// Another Actor, which reads a car's wheels and sets them
UCLASS()
class AMechanic : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ACar> Car;
	UPROPERTY() TObjectPtr<ACar> Big;
	UPROPERTY() TObjectPtr<ACar> Made;
	UPROPERTY(EditAnywhere) TSubclassOf<ASimulatedActor> Drops;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE(After = ACar::Drive) void Look();
	void Settings(UPurrWheelComponent* Wheel);
};
