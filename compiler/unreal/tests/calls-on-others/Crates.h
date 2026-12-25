// A method called on another Actor, and one a class under it overrides, wherever a call can stand: its value used, a task
// started, kept and awaited, a COMMAND that calls what is overridden, and an override that alone needs a body
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Crates.generated.h"

UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Hp = 20;
	UPROPERTY() int32 Steps = 0;

	virtual int32 Wear(int32 By) { Hp -= By; return Hp; }
	virtual int32 Size(int32 By) const { return By; }
	// Named as the function that picks a Wear would be
	int32 Wear_any(int32 By) const { return By; }
	// It has no use for what it's passed
	virtual int32 Sort(int32, bool) const { return 1; }
	virtual FMatchTask Rot(int32 By);
	FMatchTask Settle();
	// What it calls is AChest's of an AChest, as in any method
	COMMAND(WithOwnership) void Mend(int32 By) { Hp += Size(By); }

	// The Actor is anywhere, with a body or none
	SIMULATE() void Stand() { Settled(); }
	virtual void Settled() { Steps++; }
};

UCLASS()
class AChest : public ACrate
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Gold = 1;

	virtual int32 Wear(int32 By) override { Gold++; return Super::Wear(By * 2); }
	virtual int32 Size(int32 By) const override { return By * 2 + Gold; }
	virtual int32 Sort(int32 Of, bool bBig) const override { return bBig ? Of : -Of; }
	virtual FMatchTask Rot(int32 By) override;
};

// Its override alone asks for a body: the Actors of the other classes stand without one
UCLASS()
class ABarrel : public ACrate
{
	GENERATED_BODY()

public:
	ABarrel();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;

	virtual void Settled() override { Super::Settled(); if (Body->GetPhysicsLinearVelocity().Z < 0) Steps += 100; }
};

UCLASS()
class AMover : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACrate> Crate;
	UPROPERTY() FMatchTask Rotting;
	UPROPERTY() int32 X = 0;

	SIMULATE() void Go();
	FMatchTask Run();
	ACrate* Pick() const { return Crate; }
};
