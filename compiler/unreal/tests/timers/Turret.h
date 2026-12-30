// Timers, in the match's time
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "Turret.generated.h"

// A part with a timer of its own, which another Actor's code looks at
UCLASS(meta = (BlueprintSpawnableComponent))
class UShield : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0; // Whose lines are whose, in the log
	UPROPERTY() int32 Charge = 0;
	UPROPERTY() FTimerHandle Charging;

	ON(Spawned) void Start();
	void Recharge();
};

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ATurret();

	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY(EditAnywhere) float Rate = 0.25f;
	UPROPERTY() TObjectPtr<UShield> Shield;
	UPROPERTY() int32 Age = 0;
	UPROPERTY() int32 Shots = 0;
	UPROPERTY() FTimerHandle Firing;
	UPROPERTY() FTimerHandle Cooling;
	UPROPERTY() FTimerHandle Fast;
	UPROPERTY() FTimerHandle Slow;
	UPROPERTY() FTimerHandle Kept;
	UPROPERTY() int32 Tocks = 0;

	SIMULATE() void Step();
	virtual void Fire();
	void Cooled();
	void Tock();
	void Next();
	void Never();
};

// Shoots its own way, and has a timer of its own class's
UCLASS()
class ATwinTurret : public ATurret
{
	GENERATED_BODY()

public:
	UPROPERTY() FTimerHandle Second;

	ON(Spawned) void Aim();
	virtual void Fire() override;
	void FireSecond();
};

// Has one too, whose method has nothing to do with its own class
UCLASS()
class AFlareTurret : public ATwinTurret
{
	GENERATED_BODY()

public:
	ON(Spawned) void Lights();
	virtual void Fire() override;
	void Flare();
};

// Changes timers that aren't its own
UCLASS()
class AJammer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() TObjectPtr<ATurret> Target;
	UPROPERTY() int32 Age = 0;
	UPROPERTY() FTimerHandle Forced;

	SIMULATE() void Jam();
	float Left(FTimerHandle Of);
};

// Gone in a timer's own call
UCLASS()
class ATimeFuse : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Burns = 0;
	UPROPERTY() FTimerHandle Burning;

	ON(Spawned) void Light();
	void Burn();
};
