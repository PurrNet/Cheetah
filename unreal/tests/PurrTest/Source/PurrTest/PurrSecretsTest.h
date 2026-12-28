// Two Unreals in a match that hides something from one of them: PurrSecretsTest.cpp
#pragma once

#include "PurrBody.h"
#include "PurrChunkViewer.h"
#include "PurrWheel.h"
#include "Simulated.h"
#include "PurrSecretsTest.generated.h"

class UBoxComponent;

UCLASS()
class UPurse : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Gold = 1;
	UPROPERTY() TArray<int32> Coins;
};

// Everyone sees one, and not what it has. A secret one, nobody sees until it's asked for
UCLASS()
class ASafe : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ASafe();

	UPROPERTY() TObjectPtr<UBoxComponent> Door;
	UPROPERTY() TObjectPtr<UPurse> Purse;
	UPROPERTY(EditAnywhere) bool bSecret = false;
	UPROPERTY(EditAnywhere) int32 Code = 0;

	int32 Shows = 0, Hides = 0, Ticks = 0, Ends = 0; // This machine's

	ON(Spawned) void Fill()
	{
		Code += 40;
		Purse->Gold = 100;
		Purse->Coins.Add(5);
		Visibility::Set<UPurse>(this, FAudience::None());
		if (bSecret) Visibility::Set(this, FAudience::None());
	}
	ON(Shown, Local) UFUNCTION() void Appear() { Shows++; }
	ON(Hidden, Local) UFUNCTION() void Vanish() { Hides++; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
};

UENUM()
enum class EAsked : uint8 { ShowPurse, HidePurse, ShowSecret, HideOpen, ShowOpen, MakeOne, HideMade, ShowMade, DestroyOpen, Row, HideCoaches, ShowCoaches, Leave };

// Its wheel is an entity of its own, which stays where the coach is hidden
UCLASS()
class ACoach : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ACoach();
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Wheel;
};

// What the match puts in a chunk: only the player near it has it
UCLASS()
class ABuoy : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FMatchChunk Chunk;
};

// A player's, each far from the other's
UCLASS()
class ARower : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ARower() { Eyes = CreateDefaultSubobject<UPurrChunkViewerComponent>(TEXT("Eyes")); }
	UPROPERTY() TObjectPtr<UPurrChunkViewerComponent> Eyes;
};

// Does what a player asks, to what that player may not see
UCLASS()
class AButler : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Open;
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Secret;
	UPROPERTY(EditAnywhere) TObjectPtr<ASafe> Late; // As secret, and it begins to play while it rests
	UPROPERTY() TObjectPtr<ASafe> Made;
	UPROPERTY(EditAnywhere) TObjectPtr<ACoach> Coach;
	UPROPERTY() TObjectPtr<ACoach> Hired;
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Spare; // Hired's
	UPROPERTY() int32 Players = 0;
	UPROPERTY() int32 Asked = 0;
	UPROPERTY() int32 Buoys = 0;

	ON(Spawned) void Hire() { Hired = Match::Spawn<ACoach>(FVector(0, 3000, 500)); }
	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		ARower* Rower = Match::Spawn<ARower>(FVector(Players * 100000, 0, 0));
		Rower->Eyes->Radius = FIntVector(0, 0, 0);
		Rower->GiveOwnership(Player);
		Players++;
	}
	ON(ChunkLoading) void Fill(const FChunkLoading& Loading)
	{
		ABuoy* Buoy = Match::Spawn<ABuoy>(Loading.Chunk.Center());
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
