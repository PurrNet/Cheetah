// What waits for an Actor to be in the match, on the tick that spawns it
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "PurrWheel.h"
#include "Wagon.generated.h"

UCLASS()
class AWagon : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> Front;
	UPROPERTY() int32 Hp = 3;
};

UCLASS()
class ADepot : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Theirs;
	UPROPERTY() int32 Hp = 0;

	SIMULATE() void Step()
	{
		AWagon* Made = Match::Spawn<AWagon>(FVector::ZeroVector);
		Hp = Made->Hp;
		Theirs = Made->FindComponentByClass<UPurrBodyComponent>();
		Made->Front->SetDriveTorque(5);
		UPurrWheelComponent* Wheel = Made->FindComponentByClass<UPurrWheelComponent>();
	}

	// A wait says it's there, on every way to the line
	SIMULATE() void Asks() { Sends(); }
	FMatchTask Sends()
	{
		AWagon* Made = Match::Spawn<AWagon>(FVector::ZeroVector);
		if (Hp > 3) co_await Match::NextTick();
		Made->Front->SetDriveTorque(5);
		co_await Match::Wait(1);
		Made->Front->SetDriveTorque(5);
	}
};
