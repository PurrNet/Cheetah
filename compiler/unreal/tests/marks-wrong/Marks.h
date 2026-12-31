#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Simulated.h"
#include "Marks.generated.h"

// Marked for the match in classes that aren't simulated, which the match runs nothing of
UCLASS()
class ALamp : public AActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lit = 0;
	SIMULATE() void Flicker() { Lit++; }
	ON(Spawned) void Begin() { Lit = 1; }
	ON_CHANGED(Lit, Local) UFUNCTION() void Shine() { }
	COMMAND(WithOwnership) void Turn() { Lit = 0; }
	COMMAND(Dev, Local) UFUNCTION() void Dim(int32 By) { Lit -= By; }
	VIEW_CALL() UFUNCTION() void Glow() { }
	virtual void Tick(float Delta) override { Lit++; }
};

USTRUCT()
struct FWick
{
	GENERATED_BODY()
	UPROPERTY() int32 Length = 9;
	SIMULATE() void Burn() { Length--; }
};

UCLASS()
class ACandle : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FWick Wick;
	SIMULATE() void Burn() { Wick.Burn(); }
};
