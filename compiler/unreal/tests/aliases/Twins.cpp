// A const T& is a copy but where the code could tell, and a T& is the place itself
#include "CoreMinimal.h"
#include "Simulated.h"

USTRUCT()
struct FPurse
{
	GENERATED_BODY()
	UPROPERTY() int32 Gold = 1;
	UPROPERTY() int32 Seen = 0;
	void Take(int32& From) { From -= 1; Seen = Gold; }
	void Look(int32& Out) const { Out = 9; UE_LOG(LogTemp, Log, TEXT("look %d"), Gold); }
	void Merge(const FPurse& Other) { Gold += Other.Gold; }
};

UCLASS()
class ATwins : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() TArray<int32> Ages;
	UPROPERTY() TMap<int32, int32> Scores;
	UPROPERTY() FPurse Purse;

	void Hurt() { Hp -= 3; }
	void Sees(int32& Out) { Out = 5; UE_LOG(LogTemp, Log, TEXT("sees %d"), Hp); }
	void Heal(const int32& By) { Hp += By; }

	ON(Spawned) void Begin()
	{
		const int32& Kept = Hp; // Nobody can tell
		UE_LOG(LogTemp, Log, TEXT("kept %d"), Kept);
		const int32& Now = Hp;
		Hurt();
		UE_LOG(LogTemp, Log, TEXT("now %d"), Now);
		Ages.Add(1);
		Ages.Add(2);
		for (const int32& Age : Ages)
		{
			Ages[1] = 7;
			UE_LOG(LogTemp, Log, TEXT("age %d"), Age);
		}
		Scores.Add(1, 1);
		for (const auto& Pair : Scores)
		{
			Scores[Pair.Key] = 8;
			UE_LOG(LogTemp, Log, TEXT("score %d"), Pair.Value);
		}
		Sees(Hp);
		Heal(Hp);
		Purse.Look(Purse.Gold);
		Purse.Take(Purse.Gold);
		UE_LOG(LogTemp, Log, TEXT("hp %d gold %d seen %d"), Hp, Purse.Gold, Purse.Seen);
	}
};
