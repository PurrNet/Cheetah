#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Rules.generated.h"

// What a developer writes: each of these is a rule Rules.cpp has as they would write it, and hand.purr as the best Purr for it
UCLASS()
class ATarget : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 1000000;
	UPROPERTY() int32 Hits = 0;
	void Hurt(int32 Amount);
	bool IsAlive() const;
};

UCLASS()
class AChaser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Speed = 200;
	UPROPERTY() ATarget* Nearest = nullptr;
	SIMULATE() void Chase();
};

UCLASS()
class AFaller : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector Velocity = FVector(0, 0, 300);
	UPROPERTY() int32 Bounces = 0;
	SIMULATE() void Fall();
	FVector Gravity() const;
};

UCLASS()
class ATurner : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Speed = 100;
	UPROPERTY() float Turn = 90;
	SIMULATE() void Go();
};

UCLASS()
class AFlag : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Number = 0;
	UPROPERTY() bool bOn = false;
};

UCLASS()
class ARig : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Kind = 0;
	UPROPERTY() int32 Count = 0;
	COMMAND(WithSender) void Fill(FPlayerID Sender, int32 Which);
	SIMULATE() void Flags();
};
