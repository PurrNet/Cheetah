// Who sees what: a player's own cards, a whole Actor, a group of them, and what this
// machine hears of it
#pragma once

#include "Simulated.h"
#include "Cards.generated.h"

UCLASS()
class UHand : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<int32> Cards;
};

UCLASS()
class UNotes : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() FString Text;
};

UCLASS()
class ASeat : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UHand> Hand;
	UPROPERTY() TObjectPtr<UNotes> Notes;

	ON(Spawned) void Deal()
	{
		Visibility::Set<UHand>(this, FAudience::Only(OwnerId));
		Visibility::Set<UNotes>(this, FAudience::None());
		Hand->Cards.Add(7);
	}
	SIMULATE() void Play();
	ON(Shown, Local) UFUNCTION() void Appear();
	ON(Hidden, Local) UFUNCTION() void Vanish();
	ON(Hidden, Local, WithOwner) UFUNCTION() void VanishMine();
};

UCLASS()
class AClue : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Number = 0;
};

// Holds a group and an audience of its own, and passes them on
UCLASS()
class ADealer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FVisibilityGroup Clues;
	UPROPERTY() FAudience Finders;
	UPROPERTY() TMap<FPlayerID, FAudience> Teams;
	UPROPERTY() TObjectPtr<ASeat> Seat;
	UPROPERTY() TObjectPtr<AClue> Other;
	UPROPERTY() TObjectPtr<AClue> Clue;

	ON(EarlySpawned) void Open() { Clues = Visibility::CreateGroup(FAudience::None()); }
	SIMULATE() void Run();
	ON(PlayerJoined) void Join(FPlayerID Player) { Finders.Add(Player); }
	ON(PlayerLeft) void Leave(FPlayerID Player)
	{
		Finders.Remove(Player);
		Visibility::Set(Clues, Finders);
	}
	COMMAND(WithSender) void Find(FPlayerID Sender)
	{
		FAudience& Team = Teams.FindOrAdd(Sender);
		Team.Add(Sender);
		Visibility::Set(Clue, Team);
	}

private:
	FAudience Everyone(const TArray<FPlayerID>& Players) const { return Players.Num() ? FAudience::From(Players) : FAudience::All(); }
	void Share(AClue* What, FVisibilityGroup With) { Visibility::Set(What, With); }
};
