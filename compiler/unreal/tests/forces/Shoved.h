#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Shoved.generated.h"

// What pushes a body at a place of it, turns it, or moves where its weight is centered. Each floats alone, 1 meter wide
UCLASS()
class AShoved : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AShoved();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Which = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector From = FVector(0, 0, 0);
	SIMULATE() void Pushed();
	SIMULATE() void Said();
	FVector Goes() const { return Body->GetPhysicsLinearVelocity(); }
	FVector Turns() const { return Body->GetPhysicsAngularVelocityInDegrees(); }
};

// Pushes the others from outside
UCLASS()
class ABlast : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AShoved> Near;
	UPROPERTY() TObjectPtr<AShoved> Far;
	UPROPERTY() TObjectPtr<AShoved> Past;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Blow();
	void Blows(AShoved* At) const;
};

// Lets go of what it asks for, each asked for once
UCLASS()
class ATaker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<TObjectPtr<AShoved>> All;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Asked = 0;
	AShoved* Next() { return All[Asked++ % All.Num()]; }
	SIMULATE() void Take();
};
