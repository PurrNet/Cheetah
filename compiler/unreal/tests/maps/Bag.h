#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Bag.generated.h"

UENUM(BlueprintType)
enum class EOre : uint8 { Iron, Gold };

USTRUCT(BlueprintType)
struct FBagStats
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats") int32 Wins = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats") FString Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats") TArray<int32> Rounds;
};

USTRUCT()
struct FBagTeam
{
	GENERATED_BODY()
	UPROPERTY() TArray<FBagStats> Players;
	UPROPERTY() TMap<FString, int32> Kills;
};

USTRUCT(BlueprintType)
struct FTally : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite, Category = "Tally") TMap<FString, int32> Counts;
};

UCLASS()
class ABag : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Bag") TMap<FString, int32> Scores = { {TEXT("ann"), 5}, {TEXT("bo"), 2} };
	UPROPERTY(EditAnywhere, Category = "Bag") TMap<int32, FBagStats> Stats;
	UPROPERTY(EditAnywhere, Category = "Bag") TSet<int32> Seen = {3, 1, 3};
	UPROPERTY(EditAnywhere, Category = "Bag") TMap<EOre, float> Ores;
	UPROPERTY() TMap<ASimulatedActor*, int32> Hits;
	UPROPERTY() TMap<FPlayerID, int32> Turns;
	UPROPERTY() TArray<FBagStats> Rows;
	UPROPERTY() TArray<FBagTeam> Teams;
	UPROPERTY() TArray<int32> Numbers;
	UPROPERTY() ABag* Other = nullptr;
	UPROPERTY() int32 Heard = 0;
	UPROPERTY() TMap<FDateTime, int32> Shown; // A key the match can't hold: this machine's

	SIMULATE() void Run();
	ON(Tally) void Hear(const FTally& T);

private:
	void Read();
	void Change();
	void Find();
	void Loop();
	void Refer();
	void Reach();
	void Nest();
	static int32 Total(const TMap<FString, int32>& Of);
	void Bump(TMap<FString, int32>& Of);
	int32 Next();
	int32 Win();
	UPROPERTY() int32 Asked = 0;
};
