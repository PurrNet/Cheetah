#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Trader.generated.h"

// Functions that are no Actor's: a file's, a namespace's, a library class's, and a USTRUCT's own
class ATrader;

USTRUCT()
struct FGood
{
	GENERATED_BODY()

	FGood() : Count(1), Price(2.5f) { }
	FGood(int32 InId, int32 InCount, float InPrice = 1.0f) : Id(InId), Count(InCount), Price(InPrice) { }
	explicit FGood(const FString& InName);

	UPROPERTY() int32 Id = 0;
	UPROPERTY() int32 Count;
	UPROPERTY() float Price;
	UPROPERTY() FString Name;

	static constexpr int32 Most = 10;

	float Worth() const { return Count * Price; }
	float Worth(float Rate) const { return Worth() * Rate; }
	bool IsFull() const { return Count >= Most; }
	int32 Take(int32 Asked);
	void Add(int32 More) { Count = FMath::Min(Count + More, Most); }
	FGood Split(int32 Asked)
	{
		FGood Half = *this;
		Half.Count = this->Take(Asked);
		return Half;
	}
	static FGood Of(int32 Id) { return FGood(Id, Id * 2); }

	bool operator==(const FGood& Other) const { return Id == Other.Id; }
	bool operator<(const FGood& Other) const { return Worth() < Other.Worth(); }
	FGood operator*(int32 Times) const { return FGood(Id, Count * Times, Price); }
	FGood& operator+=(const FGood& Other)
	{
		Count += Other.Count;
		return *this;
	}
	explicit operator bool() const { return Count > 0; }
	friend FGood operator+(FGood A, const FGood& B)
	{
		A += B;
		return A;
	}
};

USTRUCT()
struct FRare : public FGood
{
	GENERATED_BODY()

	FRare() = default;
	explicit FRare(int32 InId, int32 InStars) : FGood(InId, 2, 0.5f), Stars(InStars) { }

	UPROPERTY() int32 Stars = 3;

	float Worth() const { return FGood::Worth() * Stars; }
	[[nodiscard]] FORCEINLINE bool IsFine() const noexcept { return Stars > 2; }
	auto Better(int32 By) const -> FRare;
	FRare& Named(const FString& InName)
	{
		Name = InName;
		return *this;
	}
	FRare& Raised(int32 By)
	{
		if (By <= 0) return *this;
		Stars += By;
		return *this;
	}
	int32 operator()(int32 Of) const { return Stars * Of; }
	FRare operator-() const { return FRare(-Id, Stars); }
	FRare& operator++()
	{
		Stars++;
		return *this;
	}
};

USTRUCT()
struct FStall
{
	GENERATED_BODY()

	UPROPERTY() TArray<FGood> Goods;
	UPROPERTY() int32 Best = 0;

	FGood& At(int32 Index) { return Goods[Index]; }
	const FGood& At(int32 Index) const { return Goods[Index]; }
	FGood& Top() { return At(Best); }
	FGood& operator[](int32 Index) { return Goods[Index]; }
	int32 Num() const { return Goods.Num(); }
	int32 Sum() const;
};

namespace Trade
{
	constexpr float Tax = 0.25f;

	inline float Taxed(float Price) { return Price * (1 + Tax); }
	float Fee(const FGood& Good, int32 Days = 2);

	using FWants = TMap<int32, FGood>;

	namespace Fair
	{
		inline int32 Share(int32 Whole, int32 Of) { return Of > 0 ? Whole / Of : 0; }
	}
}

UCLASS()
class UTradeLibrary : public UObject
{
	GENERATED_BODY()
public:
	static constexpr int32 Round = 5;

	UFUNCTION(BlueprintPure, Category = "Trade") static int32 RoundUp(int32 Value) { return (Value + Round - 1) / Round * Round; }
	UFUNCTION(BlueprintPure, Category = "Trade") static void InFives(int32 Value, int32& Fives, int32& Rest) { Fives = Value / Round; Rest = Value % Round; }
	UFUNCTION(BlueprintCallable, Category = "Trade") static void Pay(ATrader* From, ATrader* To, int32 Coins);
	static int32 Coins(const ATrader& Of);
};

typedef TArray<FGood> FGoods;

UCLASS()
class ATrader : public ASimulatedActor
{
	GENERATED_BODY()
public:
	using FPrices = TArray<float>;
	using FLedger = FRare; // Other's own name for one

	UPROPERTY() int32 Coins = 100;
	UPROPERTY() FStall Shelf;
	UPROPERTY() TArray<int32> Paid;
	UPROPERTY() FRare Ring;
	UPROPERTY() TObjectPtr<ATrader> Other;
	UPROPERTY() TArray<FString> Said;

	SIMULATE() void Run();
	void Work();

	FGood& Good(int32 Index) { return Shelf.Goods[Index]; }
	FStall& Shown() { return Shelf; }
	int32 Give(int32 Count) { return Give(Count, 1); }
	int32 Give(int32 Count, int32 Each);
	FString Give(const FString& What) { return TEXT("gave ") + What; }
	FPrices Prices(const FGoods& Goods) const;
	int32 Far(ATrader& Of) const;

private:
	void Structs();
	void Chains();
	void Places();
	void Others();
	void Named();
	void Say(const FString& What) { Said.Add(What); }
};
