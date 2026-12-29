// What code can do with an Actor on the tick that spawns it
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "PurrWheel.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Puck.generated.h"

UINTERFACE()
class UStrikeable : public UInterface
{
	GENERATED_BODY()
};

class IStrikeable
{
	GENERATED_BODY()

public:
	virtual int32 Struck(int32 By) = 0;
};

UCLASS()
class APuck : public ASimulatedActor, public IStrikeable
{
	GENERATED_BODY()

public:
	APuck();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Hits = 0;
	UPROPERTY() int32 Age = 0;

	ON(EarlySpawned) void Begin();
	SIMULATE() void Step();
	ON(Destroyed) void Gone();
	void Hit(int32 By);
	virtual int32 Struck(int32 By) override;
	void Launch(const FVector& By);
	void Rings();
	float Speed() const { return Body->GetPhysicsLinearVelocity().Size(); }
};

// Two boxes one above the other, which is two shapes, that gravity pulls
UCLASS()
class APost : public ASimulatedActor
{
	GENERATED_BODY()

public:
	APost();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) FString Named;
	UPROPERTY() int32 Age = 0;

	SIMULATE() void Step();
};

// Goes with what it's attached to
UCLASS()
class AFlag : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Age = 0;

	SIMULATE() void Step();
};

// A wheel, a box beside its own and a constraint that holds nothing yet
UCLASS()
class AWagon : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AWagon();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrWheelComponent> Front;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Side;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Hitch;
	UPROPERTY(EditAnywhere) FString Named;
	UPROPERTY() int32 Age = 0;

	SIMULATE() void Step();
	void Hold();
};

UCLASS()
class AThrower : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TSubclassOf<APuck> Kind;
	UPROPERTY(EditAnywhere) TSubclassOf<APost> PostKind;
	UPROPERTY(EditAnywhere) TSubclassOf<AWagon> WagonKind;
	UPROPERTY() TObjectPtr<APuck> Kept;
	UPROPERTY() TArray<TObjectPtr<APuck>> All;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Throw();
	APuck* Make(int32 Number, const FVector& At);
	void Push(APuck* Puck, const FVector& By) const;
	void Plant();
	void Roll();
	FMatchTask Later();
};
