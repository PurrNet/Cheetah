#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Units.generated.h"

USTRUCT()
struct FAlarm : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Loud = 1;
};

USTRUCT()
struct FShove : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 By = 1;
};

// What each class does its own way
UCLASS()
class AUnit : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Health = 10;
	UPROPERTY() TObjectPtr<AUnit> Foe;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Cap = 0;
	UPROPERTY() int32 Alarms = 0;
	UPROPERTY() int32 Shoves = 0;

	SIMULATE() virtual void Work();
	ON(Spawned) virtual void Wake();
	ON(Alarm) virtual void Hear(const FAlarm& Alarm);
	ON(Shove) virtual void Shove(const FShove& By);
	ON(PlayerJoined) virtual void Greet(FPlayerID Player);
	virtual void Hurt(int32 Amount, AUnit* From);
	virtual int32 MaxHealth() const { return 100; }
	virtual int32 Armor() const { return 0; }
	virtual FString Name() const { return TEXT("unit"); }
	UPROPERTY() int32 Paid = 0;
	virtual int32 Pay(int32 Cost) { Paid += Cost; return Paid; } // Changes its Actor and says something
};

UCLASS()
class AHarvester : public AUnit
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Carried = 0;
	UPROPERTY() int32 Hits = 0;

	virtual void Work() override;
	virtual void Wake() override;
	virtual void Hear(const FAlarm& Alarm) override;
	virtual void Shove(const FShove& By) override;
	virtual void Greet(FPlayerID Player) override;
	virtual void Hurt(int32 Amount, AUnit* From) override;
	virtual int32 MaxHealth() const override { return 80; }
	virtual int32 Armor() const override { return 1; }
	virtual FString Name() const override { return TEXT("harvester"); }
	virtual int32 Pay(int32 Cost) override { Paid += Cost * 10; return Paid; }
};

// Two steps under, with one method of the first's
UCLASS()
class AElite : public AHarvester
{
	GENERATED_BODY()
public:
	virtual int32 Armor() const override { return Super::Armor() + 2; }
	virtual FString Name() const override final { return TEXT("elite ") + Super::Name(); }
};

// Has no body of its own for what it says each does
UCLASS(Abstract)
class ABuilding : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Made = 0;
	SIMULATE(After = AUnit::Work) void Run();
	virtual void Make() PURE_VIRTUAL(ABuilding::Make, );
	virtual int32 Cost() const PURE_VIRTUAL(ABuilding::Cost, return 0;);
};

// ...and leaves it to its own kinds again
UCLASS(Abstract)
class AMine : public ABuilding
{
	GENERATED_BODY()
public:
	virtual void Make() override PURE_VIRTUAL(AMine::Make, );
	virtual int32 Cost() const override PURE_VIRTUAL(AMine::Cost, return 0;);
};

UCLASS()
class ASaltMine : public AMine
{
	GENERATED_BODY()
public:
	virtual void Make() override { Made += 100 * Cost(); }
	virtual int32 Cost() const override { return 3; }
};

UCLASS()
class ABarracks : public ABuilding
{
	GENERATED_BODY()
public:
	virtual void Make() override { Made += Cost(); }
	virtual int32 Cost() const override { return 5; }
};
