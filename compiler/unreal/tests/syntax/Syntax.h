#pragma once
#include "Simulated.h"

// Ahead of what swallows the rest of the file
UCLASS() class AUnder : public ASyntax { GENERATED_BODY() ON(Spawned) void Over() override { } };
UCLASS() class UPart : public USimulatedComponent { GENERATED_BODY() };
UCLASS() class UFiner : public UPart { GENERATED_BODY() };
UCLASS() class APaired : public ASimulatedActor { GENERATED_BODY() UPROPERTY() TObjectPtr<UPart> One; UPROPERTY() TObjectPtr<UFiner> Two; };

UCLASS()
class AOdd : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Raw[4];
	SIMULATE(WithSender) void Odd() { }
};

UCLASS()
class ASyntax : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Old() { int32* P = new int32; }
	SIMULATE() void Kept() { static int32 Count = 0; }
	SIMULATE() void Missing();
	SIMULATE() virtual void Over() { }
	COMMAND(WithOwnership) virtual void Asked() { }
	SIMULATE() void Open() { if (true { } }
};
