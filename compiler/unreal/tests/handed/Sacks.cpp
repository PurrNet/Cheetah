#include "CoreMinimal.h"
#include "Simulated.h"
#include "Sacks.generated.h"

USTRUCT()
struct FSheet
{
	GENERATED_BODY()
	UPROPERTY() TArray<int32> Marks;
	TArray<int32>& operator[](int32 At) { if (At > Marks.Num()) Marks.Add(At); return Marks; }
};

// What a function names by its T& as each class has it
UCLASS()
class ASack : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Load = {1, 2, 3};
	UPROPERTY() int32 Opened = 0;

	virtual TArray<int32>& Held() { Opened++; return Load; }
	virtual const TArray<int32>& Seen() const { return Load; }
	void Fill()
	{
		for (int32& One : Held()) One += 10;
		Tell(TEXT("fills"));
	}
	void Mend()
	{
		Held()[0]--;
		TArray<int32>& Mine = Held();
		Mine.Add(Mine.Num());
		if (Mine.Num() > 5) Mine.RemoveAt(1);
		Tell(TEXT("mends"));
	}
	void Tell(const FString& What) const
	{
		FString All;
		for (const int32 One : Seen()) All += FString::Printf(TEXT(" %d"), One);
		UE_LOG(LogTemp, Display, TEXT("%s:%s, opened %d"), *What, *All, Opened);
	}
};

UCLASS()
class ABag : public ASack
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Pocket = {5, 6};

	virtual TArray<int32>& Held() override { Opened += 2; if (Opened > 4) return Super::Held(); return Pocket; }
	virtual const TArray<int32>& Seen() const override { return Opened > 4 ? Load : Pocket; }
};

UCLASS()
class APurse : public ABag
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Coins = {7};

	virtual TArray<int32>& Held() override { this->Opened += 100; return this->Coins; }
	virtual const TArray<int32>& Seen() const override { return this->Coins; }
};

UINTERFACE()
class UHolder : public UInterface
{
	GENERATED_BODY()
};

class IHolder
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Kept() = 0;
};

UCLASS()
class UBasket : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Fruit = {1, 2};
	UPROPERTY() int32 Asked = 0;
	TArray<int32>& All() { Asked++; return Fruit; }
	void Ripen() { for (int32& One : All()) One += 100; }
};

UCLASS()
class ACart : public ASimulatedActor, public IHolder
{
	GENERATED_BODY()
public:
	ACart() { Basket = CreateDefaultSubobject<UBasket>(TEXT("Basket")); }
	UPROPERTY() UBasket* Basket;
	virtual TArray<int32>& Kept() override { Basket->Asked += 10; return Basket->Fruit; }
	void Load() { for (int32& One : Basket->All()) One += 1; Basket->Ripen(); }
};


// A Sack that gives another's, and is a holder too
UCLASS()
class ACrate : public ASack, public IHolder
{
	GENERATED_BODY()
public:
	virtual TArray<int32>& Kept() override { Opened += 1000; if (Load.Num() > 3) return Load; Load.Add(4); return Load; }
};

UCLASS()
class AWriter : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FSheet Sheet;
	UPROPERTY() ASack* Last = nullptr;
	UPROPERTY() ACart* Cart = nullptr;

	ASack*& Which(ASack* Next) { if (Next) Last = Next; return Last; }

	ON(Spawned) void Begin()
	{
		Match::Spawn<ASack>(FVector::ZeroVector);
		Match::Spawn<ABag>(FVector::ZeroVector);
		Match::Spawn<APurse>(FVector::ZeroVector);
		Cart = Match::Spawn<ACart>(FVector::ZeroVector);
		Match::Spawn<ACrate>(FVector::ZeroVector);
	}

	SIMULATE() void Go()
	{
		if (Match::Tick() > 3) return;
		for (ASack* Sack : Match::FindAll<ASack>())
		{
			for (int32& One : Sack->Held()) One *= 2;
			Sack->Tell(TEXT("doubled"));
			for (const int32 One : Sack->Seen())
			{
				Sack->Opened++;
				Sack->Held();
				UE_LOG(LogTemp, Display, TEXT("sees %d"), One);
			}
			for (int32& One : Which(Sack)->Held()) if (One > 20) One = 0;
			Sack->Fill();
		}
		Cart->Load();
		for (int32& One : Cart->Basket->All()) One += 7;
		for (const int32 One : Cart->Basket->All()) UE_LOG(LogTemp, Display, TEXT("fruit %d, asked %d"), One, Cart->Basket->Asked);
		if (IHolder* Holder = Cast<IHolder>(Cart)) for (int32& One : Holder->Kept()) One *= 3;
		for (ASimulatedActor* One : Match::FindAll<ASimulatedActor>())
		{
			IHolder* Holder = Cast<IHolder>(One);
			if (!Holder) continue;
			for (int32& Each : Holder->Kept()) { Each -= 1; UE_LOG(LogTemp, Display, TEXT("holds %d"), Each); }
		}
		for (int32& One : Sheet[Match::Tick()]) One += 3;
		for (int32 One : Sheet[0]) { Sheet.Marks[0] = 50; UE_LOG(LogTemp, Display, TEXT("marked %d"), One); }
		Change();
	}

	// ...by a line that changes it, which has no loop
	void Change()
	{
		for (ASack* Sack : Match::FindAll<ASack>())
		{
			Sack->Held()[0] = 4;
			Which(Sack)->Held().Add(Sack->Seen().Num());
			TArray<int32>& Held = Sack->Held();
			if (Held.Num() > 4) Held.RemoveAt(1);
			Held[0] += Match::Tick();
			Sack->Tell(TEXT("changed"));
			Sack->Mend();
			UE_LOG(LogTemp, Display, TEXT("took %d"), Sack->Held().Pop());
		}
		Cart->Basket->All()[0]++;
		(Match::Tick() > 1 ? Cart->Basket->All() : Last->Held()).Add(9);
		if (IHolder* Holder = Cast<IHolder>(Cart)) Holder->Kept()[1] = 8;
		for (const int32 One : Cart->Basket->Fruit) UE_LOG(LogTemp, Display, TEXT("then %d, asked %d"), One, Cart->Basket->Asked);
		Sheet[1][0] -= 2;
		UE_LOG(LogTemp, Display, TEXT("marks %d"), Sheet.Marks[0]);
	}
};
