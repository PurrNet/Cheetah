#include "Trader.h"

#include "Algo/Count.h"

static int32 Halved(int32 Value) { return Value / 2; }

static auto Third(float Of) -> float { return Of / 3; }

static FString Listed(const TArray<FGood>& Goods)
{
	FString All;
	for (const FGood& Good : Goods) All += FString::Printf(TEXT("%d:%d "), Good.Id, Good.Count);
	return All.TrimEnd();
}

static void Drain(TArray<FGood>& From, int32& Total)
{
	for (FGood& Good : From) Total += Good.Take(1);
}

namespace
{
	int32 Swap(int32& A, int32& B)
	{
		const int32 Was = A;
		A = B;
		B = Was;
		return A - B;
	}

	int32 Fallen(int32 From)
	{
		if (From <= 0) return 0;
		return From + Fallen(From - 1);
	}

	int32 Richest(const TArray<ATrader*>& All)
	{
		int32 Most = 0;
		for (const ATrader* One : All) Most = FMath::Max(Most, UTradeLibrary::Coins(*One));
		return Most;
	}
}

float Trade::Fee(const FGood& Good, int32 Days)
{
	return Taxed(Good.Worth()) * Days;
}

FGood::FGood(const FString& InName) : FGood(7, 3)
{
	if (InName.IsEmpty()) return;
	Name = InName.ToUpper();
	Price += InName.Len();
}

int32 FGood::Take(int32 Asked)
{
	const int32 Taken = FMath::Min(Asked, Count);
	Count -= Taken;
	return Taken;
}

auto FRare::Better(int32 By) const -> FRare
{
	FRare One = *this;
	One.Stars += By;
	return One;
}

int32 FStall::Sum() const
{
	int32 All = 0;
	for (const FGood& Good : Goods) All += Good.Count;
	return All;
}

void UTradeLibrary::Pay(ATrader* From, ATrader* To, int32 Coins)
{
	From->Coins -= Coins;
	To->Coins += Coins;
	To->Paid.Add(Coins);
}

int32 UTradeLibrary::Coins(const ATrader& Of)
{
	return Of.Coins;
}

int32 ATrader::Give(int32 Count, int32 Each)
{
	Coins -= Count * Each;
	return Coins;
}

void ATrader::Run()
{
	if (Match::Tick() == 1 && !Other) Other = Match::Spawn<ATrader>(FVector::ZeroVector);
	if (Match::Tick() != 2 || !Other) return;
	Work();
	for (const FString& Line : Said) { UE_LOG(LogTemp, Log, TEXT("%s"), *Line); }
}

void ATrader::Work()
{
	Say(FString::Printf(TEXT("halved %d, up %d, fallen %d"), Halved(9), UTradeLibrary::RoundUp(11), Fallen(4)));
	Say(FString::Printf(TEXT("share %d, tax %.2f"), Trade::Fair::Share(10, 3), Trade::Taxed(8)));
	Structs();
	Chains();
	Places();
	Others();
	Named();
}

void ATrader::Structs()
{
	FGood None;
	FGood Apple(1, 4, 0.5f);
	const FGood Pear = FGood(2, 6);
	FGood Named(TEXT("plum"));
	Say(FString::Printf(TEXT("none %d %.1f, apple %.1f, pear %.1f, %s %.1f"), None.Count, None.Price, Apple.Worth(), Pear.Worth(2), *Named.Name, Named.Price));
	const int32 Taken = Apple.Take(3);
	Say(FString::Printf(TEXT("took %d, left %d"), Taken, Apple.Count));
	Apple.Add(20);
	const FGood Half = Apple.Split(4);
	Say(FString::Printf(TEXT("half %d of %d, full %s"), Half.Count, Apple.Count, Apple.IsFull() ? TEXT("yes") : TEXT("no")));
	Say(FString::Printf(TEXT("same %d, not %d, less %d"), Apple == Half ? 1 : 0, Apple != Pear ? 1 : 0, Apple < Pear ? 1 : 0));
	Apple += Pear;
	const FGood Both = Apple + Pear * 2;
	Say(FString::Printf(TEXT("both %d, of %d"), Both.Count, FGood::Of(3).Count));
	FGood Empty;
	Empty.Count = 0;
	if (!Empty && Both) Say(TEXT("one is empty"));
	FRare Gem;
	Gem.Id = 9;
	Gem.Add(1);
	const FGood Plain = Gem;
	Say(FString::Printf(TEXT("gem %.1f, plain %.1f"), Gem.Worth(), Plain.Worth()));
	Say(FString::Printf(TEXT("fee %.3f %.3f"), Trade::Fee(Pear), Trade::Fee(Pear, 1)));
}

void ATrader::Chains()
{
	Ring = FRare(5, 1);
	Ring.Named(TEXT("ring")).Raised(4).Raised(-1).Count++;
	++Ring;
	Say(FString::Printf(TEXT("ring %s %d of %d, %.1f, asked %d"), *Ring.Name, Ring.Stars, Ring.Count, Third(Ring.Worth()), Ring(10)));
	const FRare Other5 = Ring.Better(2).Named(TEXT("other"));
	Say(FString::Printf(TEXT("%s %d, ring %s, less %d, fine %d"), *Other5.Name, Other5.Stars, *Ring.Name, (-Ring).Id, Ring.Better(-5).IsFine() ? 1 : 0));
	Other->Ring.Named(TEXT("theirs")).Raised(2);
	Say(FString::Printf(TEXT("%s %d"), *Other->Ring.Name, Other->Ring(1)));
}

void ATrader::Places()
{
	Shelf.Goods = { FGood(1, 4), FGood(2, 1, 9), FGood(3, 6, 0.5f) };
	Shelf.Best = 1;
	Shelf.At(0).Count = 9;
	Shelf.Top().Price++;
	Shelf[2].Take(2);
	Good(2).Name = TEXT("fig");
	FGood& First = Good(0);
	First.Count--;
	Shown().Goods.Add(FGood(TEXT("date")));
	Say(Listed(Shelf.Goods));
	Say(FString::Printf(TEXT("top %.1f, %s, %d of %d"), Shelf.Top().Worth(), *Shelf.At(2).Name, Shelf.Num(), Shelf.Sum()));
	int32 Total = 0;
	Drain(Shelf.Goods, Total);
	int32 A = 3, B = 5;
	const int32 Apart = Swap(A, B);
	Say(FString::Printf(TEXT("drained %d, %s, swapped %d %d %d"), Total, *Listed(Shelf.Goods), A, B, Apart));
	const FGood Wanted(3, 0);
	Say(FString::Printf(TEXT("found %d %d, has %d"), Shelf.Goods.Find(Wanted), Shelf.Goods.Find(FGood(8, 0)), Shelf.Goods.Contains(Wanted) ? 1 : 0));
	Shelf.Goods.AddUnique(Wanted);
	Shelf.Goods.Add(Wanted);
	const int32 Counted = Algo::Count(Shelf.Goods, Wanted), Removed = Shelf.Goods.Remove(Wanted);
	Say(FString::Printf(TEXT("counted %d, removed %d, %s"), Counted, Removed, *Listed(Shelf.Goods)));
	Shelf.Goods.Sort();
	Say(Listed(Shelf.Goods));
}

void ATrader::Others()
{
	Other->Shelf.Goods.Add(FGood(4, 4));
	Other->Good(0).Count += 5;
	Other->Shown()[0].Take(2);
	Other->Shelf.Goods[0].Add(1);
	Say(Listed(Other->Shelf.Goods));
	UTradeLibrary::Pay(this, Other, 30);
	Say(FString::Printf(TEXT("coins %d %d, richest %d"), Coins, Other->Coins, Richest({ this, Other })));
	const int32 One = Give(5), Three = Give(5, 3);
	Say(FString::Printf(TEXT("%d, %d, %s"), One, Three, *Give(TEXT("all"))));
	ATrader& Them = *Other;
	Swap(Coins, Them.Coins);
	Say(FString::Printf(TEXT("after %d %d"), Coins, Other->Coins));
	Coins += Far(*Other);
	Other->Coins += Far(*Other);
	Say(FString::Printf(TEXT("far %d %d"), Coins, Other->Coins));
}

int32 ATrader::Far(ATrader& Of) const
{
	return Of.Coins;
}

ATrader::FPrices ATrader::Prices(const FGoods& Goods) const
{
	FPrices All;
	for (const FGood& Good : Goods) All.Add(Good.Price);
	return All;
}

static float Dearest(const ATrader::FPrices& All)
{
	using M = FMath;
	float Most = 0;
	for (const float One : All) Most = M::Max(Most, One);
	return Most;
}

// Types by names of the project's own
void ATrader::Named()
{
	using FMany = TArray<FGoods>;
	typedef FGood FOne;
	const FGoods Two = { FOne(1, 1, 4), FOne(2, 5, 0.5f) };
	FMany Many;
	Many.Add(Two);
	Many.Add({ FOne(3, 3) });
	Trade::FWants Wants;
	for (const FGoods& All : Many) for (const FOne& Good : All) Wants.Add(Good.Id, Good);
	FLedger Kept(6, 2);
	Kept.Raised(1);
	const FPrices Each = Prices(Many[0]);
	Say(FString::Printf(TEXT("wants %d, dearest %.1f of %d, kept %d"), Wants.Num(), Dearest(Each), Each.Num(), Kept.Stars));
}
