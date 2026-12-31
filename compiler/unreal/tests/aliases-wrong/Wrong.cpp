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
class ATwin : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 1;
	UPROPERTY() int32 Mp = 1;
	UPROPERTY() TObjectPtr<ATwin> Other;
	UPROPERTY() TArray<int32> Ages;
	UPROPERTY() FPurse Purse;
	UPROPERTY() TMap<int32, int32> Scores;
	void Heal(const int32& By) { Hp += By; Hp += By; }
	void Set(int32& To) { To = 4; Hp += 1; }
	void Both(int32& A, int32& B) { A = 5; Hp = B; }
	void First(int32& A) { A = 5; Hp = Ages[0]; }
	virtual void Hit(const int32& By) { Hp -= By; }

	SIMULATE() void Go()
	{
		if (!Other) return;
		Heal(Hp);
		Other->Heal(Other->Hp);
		Other->Set(Other->Hp);
		Other->Hit(Other->Hp);
		Both(Ages[0], Ages[0]);
		First(Ages[0]);
		Purse.Merge(Purse);
		auto Show = [&](const int32& Age) { Ages[0] = 5; Hp = Age; };
		Show(Ages[1]);
		(Hp > 3 ? Hp : Mp + 1) = 4;
		for (auto Pair : Scores) Pair.Value = 0;
		for (auto& Pair : Scores) Pair.Key = 0;
		Many();
	}

	// The lines after each are written once for either place it may be
	void Many()
	{
		int32& One = Hp > 1 ? Hp : Mp;
		int32& Two = Hp > 2 ? Hp : Mp;
		int32& Three = Hp > 3 ? Hp : Mp;
		int32& Four = Hp > 4 ? Hp : Mp;
		int32& Five = Hp > 5 ? Hp : Mp;
		int32& Six = Hp > 6 ? Hp : Mp;
		One = Two = Three = Four = Five = Six = 1;
	}
};

UCLASS()
class ALoud : public ATwin
{
	GENERATED_BODY()
public:
	virtual void Hit(const int32& By) override { Hp -= By; Hp -= By; }
};
