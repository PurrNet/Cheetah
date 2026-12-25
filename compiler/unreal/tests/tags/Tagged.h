// An Actor's tags and what finds Actors, by Unreal's own names: each tag is named in the code
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Tagged.generated.h"

UCLASS()
class AFoe : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Burned = 0;
	UPROPERTY(EditAnywhere) FName Clan = TEXT("Wild");
	UPROPERTY(EditAnywhere) TMap<FName, int32> Likes;
	UPROPERTY() TArray<FName> Clans;
	TArray<FName> Seen; // This machine's own

	bool IsBoss() const { return ActorHasTag(TEXT("Boss")); }
	SIMULATE() void Burn();
	COMMAND(WithSender) void Join(FPlayerID Sender, FName Side);
	VIEW_CALL() UFUNCTION() void Joined(FName Side, FName Left) { Seen = { Side, Left }; }
	ON(EarlySpawned) void Made();
};

UCLASS()
class AFoeBig : public AFoe
{
	GENERATED_BODY()
};

UCLASS()
class ATorch : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<AFoe> Watched;
	UPROPERTY() int32 Kept = 0;

	static inline const FName Burning = TEXT("On fire");

	SIMULATE() void Work();
	void Count(const TCHAR* When);
};
