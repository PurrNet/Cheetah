#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Crate.generated.h"

// Bodies, what touches them and what a trace meets, in Unreal's centimeters
UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACrate();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Touches = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	ON(Touched) void Land(const FTouched& Touch);
	ON(Hit) void Bump(const FHit& Hit);
	UPROPERTY() int32 Seen = 0;
	UPROPERTY() int32 Steps = 0;
	SIMULATE(Before = Stages::Tick) void Early() { Seen = Ticks; }
	SIMULATE(After = Stages::Tick) void Late();
	SIMULATE(After = Stages::Physics) void Stepped();
	void Kick(const FVector& By) { Body->AddImpulse(By, true); }
};

UCLASS()
class ALift : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ALift();
	UPROPERTY() TObjectPtr<ACrate> Crate;
	UPROPERTY(EditAnywhere) TSubclassOf<ASimulatedActor> Drops;
	UPROPERTY() int32 Entered = 0;
	UPROPERTY() TArray<TObjectPtr<ACrate>> Near;
	UPROPERTY() float Top = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Rise();
	ON(Touched) void Enter(const FTouched& Touch);
	ON(Parted) void Leave(const FParted& Touch);
	bool Looks(FHitResult& Hit) const { return Match::LineTrace(Hit, FVector(0, 0, 1000), FVector(0, 0, -1000)); }
};

// Stops some kinds of object and lets another come into it
UCLASS()
class APod : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<APod> Other;
	UPROPERTY() int32 Entered = 0;
	UPROPERTY() int32 Left = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Drift();
	ON(Touched) void Enter(const FTouched& Touch) { Entered += Touch.bSensor && Cast<APod>(Touch.Other) ? 1 : 100; }
	ON(Parted) void Leave(const FParted& Touch) { Left++; }
};
