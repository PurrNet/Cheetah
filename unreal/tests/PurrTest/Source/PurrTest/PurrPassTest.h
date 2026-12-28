// A ball two Unreals pass between them: C01_lifecycle, C02_commands_ownership and C03_events_local_verified
// of a match one hosts and the other joins. PurrPassTest.cpp
#pragma once

#include "Simulated.h"
#include "set-input/Aimer.h"
#include "PurrPassTest.generated.h"

class UPurrMatch;

USTRUCT()
struct FKicked : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Kick = 0;
	UPROPERTY() FPlayerID By;
};

USTRUCT()
struct FWhistle : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Pass = 0;
};

USTRUCT()
struct FThrown
{
	GENERATED_BODY()
	UPROPERTY() FPlayerID To;
	UPROPERTY() float Speed = 0;
};

USTRUCT()
struct FMarked
{
	GENERATED_BODY()
	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() FVector At = FVector::ZeroVector;
};

// How a ball is passed: a command's value
USTRUCT()
struct FPassed : public FThrown
{
	GENERATED_BODY()
	UPROPERTY() bool bHigh = false;
	UPROPERTY() FString Shout;
	UPROPERTY() TArray<int32> Marks;
	UPROPERTY() TArray<FMarked> Places;
};

UCLASS()
class ABall : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FString> Order;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Players = 0;
	UPROPERTY() int32 Lefts = 0;
	UPROPERTY() int32 Grabs = 0;
	UPROPERTY() int32 Passes = 0;
	UPROPERTY() int32 Kicks = 0;
	UPROPERTY() bool bFired = false;
	UPROPERTY() FPlayerID From;
	UPROPERTY() FPassed Last;

	// This machine's: what it heard, as the match was guessed and once the server confirmed it
	int32 Heard = 0, Sure = 0, Whistles = 0, SureWhistles = 0;
	FPlayerID Kicker;

	ON(EarlySpawned) void Make() { Order.Add(TEXT("made")); }
	ON(Spawned) void Place() { Order.Add(TEXT("placed")); }
	SIMULATE() void Roll()
	{
		if (!Ticks) Order.Add(TEXT("ticked"));
		Ticks++;
	}
	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		Players++;
		if (OwnerId == FPlayerID()) GiveOwnership(Player);
	}
	ON(PlayerLeft) void Leave(FPlayerID Player) { Lefts++; }

	COMMAND(WithSender) void Grab(FPlayerID Sender)
	{
		Grabs++;
		GiveOwnership(Sender);
	}
	COMMAND(WithSender, WithOwnership) void Pass(FPlayerID Sender, const FPassed& How)
	{
		Passes++;
		From = Sender;
		Last = How;
		GiveOwnership(How.To);
		Match::Send(FWhistle{.Pass = Passes});
	}
	SIMULATE(WithOwner) void Kick(const FAimInput& In)
	{
		if (In.bFire && !bFired)
		{
			Kicks++;
			Send(FKicked{.Kick = Kicks, .By = OwnerId});
		}
		bFired = In.bFire;
	}

	ON(Kicked, Local) UFUNCTION() void HearKick(const FKicked& Kicked)
	{
		Heard++;
		Kicker = Kicked.By;
	}
	ON(Kicked, Local, Verified) UFUNCTION() void HearSure(const FKicked& Kicked) { Sure++; }
	ON(Whistle, Local) UFUNCTION() void HearWhistle(const FWhistle& Whistle) { Whistles += Whistle.Pass; }
	ON(Whistle, Local, Verified) UFUNCTION() void HearSureWhistle(const FWhistle& Whistle) { SureWhistles += Whistle.Pass; }
};

// What the one who joined does with the ball, and then what the one who hosts has of it
void CheckPassing(UPurrMatch* Match, ABall* Ball);
void CheckPassed(UPurrMatch* Match, ABall* Ball);
