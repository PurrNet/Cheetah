#pragma once
#include "Simulated.h"

UCLASS() class AHeard : public ASimulatedActor { GENERATED_BODY() VIEW_CALL(Local) UFUNCTION() void Heard() { } };
UCLASS() class ATwice : public ASimulatedActor { GENERATED_BODY() VIEW_CALL() SIMULATE() UFUNCTION() void Twice() { } };

UCLASS()
class AMarked : public ASimulatedActor
{
	GENERATED_BODY()
public:
	VIEW_CALL() UFUNCTION() virtual void Plays() { }
	VIEW_CALL() UFUNCTION() virtual void Rings() { }
	VIEW_CALL(Verified) UFUNCTION() virtual void Tolls() { }
};

// One that overrides a VIEW_CALL is one, as its base says: the first two say otherwise
UCLASS()
class AUnder : public AMarked
{
	GENERATED_BODY()
public:
	SIMULATE() virtual void Plays() override { }
	VIEW_CALL(Verified) virtual void Rings() override { }
	VIEW_CALL(Verified) virtual void Tolls() override { }
};
