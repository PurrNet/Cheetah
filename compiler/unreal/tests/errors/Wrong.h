#pragma once
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT() struct FPing : public FMatchEvent { GENERATED_BODY() UPROPERTY() int32 N = 0; };
class AActor;
UCLASS() class APlain : public AActor { GENERATED_BODY() };
UCLASS() class AOther : public ASimulatedActor { GENERATED_BODY() };

UCLASS() class UHeart : public USimulatedComponent { GENERATED_BODY() public: UPROPERTY() int32 Beats = 0; };
UCLASS() class ULamp : public UActorComponent { GENERATED_BODY() };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Health = 3;
	UPROPERTY() FRotator Facing;
	UPROPERTY() AWrong* Next = nullptr;
	UPROPERTY() TSubclassOf<AWrong> Kind;
	UPROPERTY() TSubclassOf<AOther> Other;
	UPROPERTY() TSubclassOf<APlain> Outside;
	UPROPERTY() TObjectPtr<UHeart> Heart;
	float Flash = 0;
	SIMULATE() void Run();
	SIMULATE(Before = Stages::Tick, After = Stages::Tick) void Both() { Health = 1; }
	void Change() { Health--; }
	virtual void Later() { }
};
