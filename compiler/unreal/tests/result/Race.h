#pragma once
#include "Simulated.h"
#include "Race.generated.h"

UENUM(BlueprintType) enum class EEnding : uint8 { Finished, TimeUp };

USTRUCT(BlueprintType) struct FPlacement { GENERATED_BODY()  UPROPERTY() FPlayerID Player;  UPROPERTY() float Time = 0; };

/** What the race came to */
USTRUCT(BlueprintType)
struct FRaceResult : public FMatchResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FPlayerID Winner;
	UPROPERTY() EEnding Ending = EEnding::Finished;
	UPROPERTY() TArray<FPlacement> Placements;
	UPROPERTY() TMap<FPlayerID, int32> Laps;
	UPROPERTY(BlueprintReadWrite) FString Track = TEXT("Harbour");
	UPROPERTY(BlueprintReadWrite) float Longest = 0;
};

USTRUCT() struct FBonus : public FMatchEvent { GENERATED_BODY()  UPROPERTY() int32 Laps = 1; };

UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lap = 0;
	UPROPERTY() float Distance = 0;
	UPROPERTY() FRaceResult Seen;

	SIMULATE() void Run()
	{
		Distance += 3000 * Match::DeltaTime();
		if (Distance < 100) return;
		Distance = 0;
		Lap++;
		if (Lap == 2) Send(FBonus{});
		Match::Result<FRaceResult>().Laps.Add(OwnerId, Lap);
		if (Lap < 3) return;
		Place();
		Match::Finish();
	}

	// A method of its own that changes it, by another name of it
	void Place()
	{
		FRaceResult& Result = Match::Result<FRaceResult>();
		Result.Placements.Add({OwnerId, Match::Time()});
		if (Leading() == FPlayerID()) Result.Winner = OwnerId;
		Result.Longest = FMath::Max(Result.Longest, Match::Time());
		Result.Placements[0].Time += 0.5f;
	}

	FPlayerID Leading() const { return Match::Result<FRaceResult>().Winner; }

	ON(Bonus) void Skip(const FBonus& E) { Match::Result<FRaceResult>().Laps[OwnerId] += E.Laps; }

	SIMULATE() void Watch()
	{
		const FRaceResult& Now = Match::Result<FRaceResult>();
		if (Now.Laps.Num() > 1) Seen = Now;
		if (Now.Placements.Num() > 0) UE_LOG(LogTemp, Display, TEXT("won in %.2f on %s, %d placed, %d laps"), Now.Longest, *Now.Track, Now.Placements.Num(), Now.Laps[OwnerId]);
	}
};

UCLASS()
class ARaceClock : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Count()
	{
		if (Match::Time() < 60) return;
		FRaceResult Over = Match::Result<FRaceResult>();
		Over.Ending = EEnding::TimeUp;
		Match::Result<FRaceResult>() = Over;
		Match::Finish();
	}
};
