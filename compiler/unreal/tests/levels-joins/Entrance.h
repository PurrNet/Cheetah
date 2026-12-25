#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "Entrance.generated.h"

// What a player gets in each level the match opens (docs/pages/scene-loads.md, A scene loaded alone)
UCLASS()
class ANewcomer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Came() { UE_LOG(LogTemp, Display, TEXT("a guest in %s at %d"), *UGameplayStatics::GetCurrentLevelName(this), Match::Tick()); }
	ON(Destroyed) void Went() { UE_LOG(LogTemp, Display, TEXT("a guest goes at %d"), Match::Tick()); }
};

// Counts who joins, and makes each a guest
UCLASS()
class AEntrance : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Joined = 0;

	ON(PlayerJoined) void Greet(FPlayerID Player)
	{
		Joined++;
		Match::Spawn<ANewcomer>(GetActorLocation());
		UE_LOG(LogTemp, Display, TEXT("%d joined here at %d"), Joined, Match::Tick());
	}
};

// Makes each a guest and writes nothing of its own: what it makes is its level's all the same
UCLASS()
class ALobby : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(PlayerJoined) void Greet(FPlayerID Player) { Match::Spawn<ANewcomer>(FVector(1, 0, 0)); }
};

// Opens the next level, which it stays for, so it hears each player's own join and no other
UCLASS()
class AGuide : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Came() { Match::Keep(this); }
	ON(PlayerJoined) void Greet(FPlayerID Player) { UE_LOG(LogTemp, Display, TEXT("the guide meets a player at %d"), Match::Tick()); }
	SIMULATE() void Lead()
	{
		if (Match::Tick() == 3) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));
	}
};
