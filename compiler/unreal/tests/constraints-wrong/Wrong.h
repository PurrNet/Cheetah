#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class UOwnHinge : public UPhysicsConstraintComponent
{
	GENERATED_BODY()
public:
	UOwnHinge();
};

USTRUCT()
struct FSnapped : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() UPhysicsConstraintComponent* Which = nullptr;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) UPhysicsConstraintComponent* Hinge;
	UPROPERTY(VisibleAnywhere) TArray<UPhysicsConstraintComponent*> Hinges;
	UPROPERTY(VisibleAnywhere) UBoxComponent* Box;
	UPROPERTY() float Turned = 0;
	UPROPERTY() AWrong* Other;

	COMMAND(WithOwnership) void Snap(UPhysicsConstraintComponent* Which) { Which->BreakConstraint(); }
	ON(Snapped) void Heard(const FSnapped& Of) { Turned = 0; }
	VIEW_CALL() UFUNCTION() void Shows(UPhysicsConstraintComponent* Which) {}
	ON_CHANGED(Hinge) void Swapped() {}
	SIMULATE() void Assigns();
	SIMULATE() void Calls();
	SIMULATE() void Holds();
	SIMULATE() void Finds();
};
