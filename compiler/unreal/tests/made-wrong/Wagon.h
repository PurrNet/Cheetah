// What waits for an Actor to be in the match, on the tick that spawns it
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "PurrWheel.h"
#include "Wagon.generated.h"

UINTERFACE()
class URung : public UInterface
{
	GENERATED_BODY()
};

class IRung
{
	GENERATED_BODY()

public:
	virtual void Ring() = 0;
};

UCLASS()
class AWagon : public ASimulatedActor, public IRung
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> Front;
	UPROPERTY() int32 Hp = 3;

	virtual void Ring() override { Hp--; }
	void Go() { Hp++; }
	int32 Left() const { return Hp; }
};

UCLASS()
class ADepot : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Theirs;
	UPROPERTY() TObjectPtr<AWagon> Wagon;
	UPROPERTY() int32 Hp = 0;

	SIMULATE() void Step()
	{
		AWagon* Made = Match::Spawn<AWagon>(FVector::ZeroVector);
		Hp = Made->Hp;
		Theirs = Made->FindComponentByClass<UPurrBodyComponent>();
		Made->Go();
		Hp = Made->Left();
		Wagon = Made;
		Wagon->Go();
		Made->Front->SetDriveTorque(5);
		UPurrWheelComponent* Wheel = Made->FindComponentByClass<UPurrWheelComponent>();
		if (IRung* Rung = Cast<IRung>(Made)) Rung->Ring();
		AWagon* Same = Cast<AWagon>(Made);
		Same->Go();
		Same = Wagon.Get() == Made ? nullptr : Same;
	}

	// A wait says it's there, on every way to the line
	SIMULATE() void Asks() { Sends(); }
	FMatchTask Sends()
	{
		AWagon* Made = Match::Spawn<AWagon>(FVector::ZeroVector);
		if (Hp > 3) co_await Match::NextTick();
		Made->Go();
		co_await Match::Wait(1);
		Made->Go();
		Made->Front->SetDriveTorque(5);
	}
};
