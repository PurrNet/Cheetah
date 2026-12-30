// The place itself by another name, where what runs meanwhile changes it: an own field, another Actor's, an item, a part
// of itself, one of two
#include "CoreMinimal.h"
#include "Simulated.h"

USTRUCT()
struct FPurse
{
	GENERATED_BODY()
	UPROPERTY() int32 Gold = 1;
	UPROPERTY() int32 Gems = 1;
	void Merge(const FPurse& Other) { Gold += Other.Gold; Gems += Other.Gold; }
};

UCLASS()
class APair : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 3;
	UPROPERTY() int32 Mp = 7;
	UPROPERTY() TObjectPtr<APair> Other;
	UPROPERTY() TArray<int32> Ages;
	UPROPERTY() TArray<FPurse> Purses;
	UPROPERTY() FPurse Purse;

	void Heal(const int32& By) { Hp += By; Hp += By; }
	void Set(int32& To) { To = 4; Hp += 1; }
	void Both(int32& A, int32& B) { A = 5; Hp = B; B += 1; }
	void First(int32& A) { A = 6; Hp = Ages[0]; }
	void Pay(const FPurse& From) { Purses[0].Gold += 10; Hp = From.Gold; }
	virtual void Hit(const int32& By) { Hp -= By; }
	int32 Drain(const int32& From) { Hp -= 2; Mp -= 2; return From; }
	const FPurse& Best() const { return Purses[0].Gold > Purses[1].Gold ? Purses[0] : Purses[1]; }
	void Say(const TCHAR* At) { UE_LOG(LogTemp, Log, TEXT("%s: hp %d mp %d ages %d %d gold %d gems %d"), At, Hp, Mp, Ages[0], Ages[1], Purse.Gold, Purse.Gems); }

	ON(Spawned) void Begin()
	{
		Ages.Add(1);
		Ages.Add(2);
		Purses.Add(FPurse());
		Purses.Add(FPurse());
	}

	SIMULATE() void Go()
	{
		if (!Other || Hp != 3) return;
		Heal(Hp);
		Say(TEXT("heal"));
		Other->Heal(Other->Hp);
		Other->Say(TEXT("its heal"));
		Other->Set(Other->Hp);
		Other->Say(TEXT("its set"));
		Other->Hit(Other->Hp);
		Other->Say(TEXT("its hit"));
		Both(Ages[0], Ages[0]);
		Say(TEXT("both"));
		First(Ages[0]);
		Say(TEXT("first"));
		Purse.Merge(Purse);
		Say(TEXT("merge"));
		const int32& Least = Hp > 3 ? Hp : Mp;
		Hp = 1;
		Mp = Least;
		Say(TEXT("least"));
		auto Show = [&](const int32& Age) { Ages[1] = 5; Hp = Age; };
		Show(Ages[1]);
		Say(TEXT("show"));
		Pay(Purses[0]);
		Say(TEXT("pay"));
		const int32 Left = Drain(Hp > 3 ? Hp : Mp);
		UE_LOG(LogTemp, Log, TEXT("left %d, best %d"), Left, Best().Gold);
		for (const FPurse& Each : Purses)
		{
			Purses[1].Gold += 1;
			UE_LOG(LogTemp, Log, TEXT("each %d"), Each.Gold);
		}
	}
};

UCLASS()
class ALoudPair : public APair
{
	GENERATED_BODY()
public:
	virtual void Hit(const int32& By) override { Hp -= By; Hp -= By; }
};
