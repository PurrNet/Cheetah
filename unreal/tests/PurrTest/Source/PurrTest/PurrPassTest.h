// A ball two Unreals pass between them: C01_lifecycle, C02_commands_ownership and C03_events_local_verified
// of a match one hosts and the other joins. PurrPassTest.cpp
#pragma once

#include "PurrSecretsTest.h"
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

	// Does what a player asks, to what that player may not see: PurrSecretsTest.cpp
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Open;
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Secret;
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Late; // As secret, and it begins to play while it rests
	UPROPERTY() TObjectPtr<ASafe> Made;
	UPROPERTY(EditAnywhere) TObjectPtr<ACoach> Coach;
	UPROPERTY() TObjectPtr<ACoach> Hired;
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Spare; // Hired's
	UPROPERTY() int32 Rowers = 0;
	UPROPERTY() int32 Asked = 0;
	UPROPERTY() int32 Buoys = 0;

	ON(Spawned) void Hire() { Hired = Match::Spawn<ACoach>(FVector(0, 3000, 500)); }
	ON(PlayerJoined) void Launch(FPlayerID Player)
	{
		ARower* Rower = Match::Spawn<ARower>(FVector(Rowers * 100000, 0, 0));
		Rower->Eyes->Radius = FIntVector(0, 0, 0);
		Rower->GiveOwnership(Player);
		Rowers++;
	}
	ON(ChunkLoading) void Fill(const FChunkLoading& Loading)
	{
		// Only the player near it has it
		AIslet* Buoy = Match::Spawn<AIslet>(Loading.Chunk.Center());
		Buoy->Chunk = Loading.Chunk;
		Chunks::Attach(Buoy, Loading.Chunk);
		Buoys++;
	}
	COMMAND(WithSender) void Ask(FPlayerID Sender, EAsked What)
	{
		Asked++;
		Spare = Hired->Wheel;
		switch (What)
		{
			case EAsked::ShowPurse: Visibility::Set<UPurse>(Open, FAudience::Only(Sender)); break;
			case EAsked::HidePurse: Visibility::Set<UPurse>(Open, FAudience::None()); break;
			case EAsked::ShowSecret:
				Visibility::Set(Secret, FAudience::Only(Sender));
				Visibility::Set(Late, FAudience::Only(Sender));
				break;
			case EAsked::HideOpen: Visibility::Set(Open, FAudience::None()); break;
			case EAsked::ShowOpen: Visibility::Set(Open, FAudience::All()); break;
			case EAsked::MakeOne: Made = Match::Spawn<ASafe>(FVector(0, 0, 500)); break;
			case EAsked::HideMade: Visibility::Set(Made, FAudience::None()); break;
			case EAsked::ShowMade: Visibility::Set(Made, FAudience::Only(Sender)); break;
			case EAsked::DestroyOpen: Open->Destroy(); break;
			case EAsked::Row:
				for (ARower* Rower : Match::FindAll<ARower>())
				{
					if (Rower->OwnerId == Sender) Rower->SetActorLocation(FVector(0, 0, 0));
				}
				break;
			case EAsked::HideCoaches:
				Visibility::Set(Coach, FAudience::None());
				Visibility::Set(Hired, FAudience::None());
				break;
			case EAsked::ShowCoaches:
				Coach->Wheel->SetSteerAngle(20);
				Hired->Wheel->SetSteerAngle(20);
				Visibility::Set(Coach, FAudience::All());
				Visibility::Set(Hired, FAudience::All());
				break;
			case EAsked::Leave: break;
		}
	}
};

// What the one who joined does with the ball, and then what the one who hosts has of it
void CheckPassing(UPurrMatch* Match, ABall* Ball);
void CheckPassed(UPurrMatch* Match, ABall* Ball);
