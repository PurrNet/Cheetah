#include "Shop.h"

static const FVector Up(0, 0, 1);
static const FVector Side = FVector(0, 1, 0);
static const FVector Slanted(FMath::Sqrt(2.0f), Up.Z, FMath::Max(1, 2));
static const FVector Ahead(FVector::ForwardVector);
static const FRotator Turned{0, 90, 0};
static const TArray<int32> Primes = { 2, 3, 5 };
static constexpr float Rates[] = { 0.5f, 1, 2 };
static constexpr int32 Sizes[3] = { 4, 5, 6 };
static const TCHAR* const Greeting = TEXT("hello");
static const TArray<FString> Names = { TEXT("ann"), TEXT("bob"), TEXT("cat") };
static const TCHAR* Words[] = { TEXT("one"), TEXT("two") };
static const TArray<FWare> Wares = { FWare(1), FWare(2, 2.5f), 7 };
static const TArray<FVector> Places = { FVector(1, 0, 0), Up, { 0, 2, 0 } };
static constexpr FSpot Spots[] = { { 1, 2.5f }, { 3, 4 } };
static constexpr int32 Low = 2, Top = FMath::Max(Low, 5), Odds[] = { 1, 3 }, Even = 4;

const int32 Tuning::Most = 9;
const TArray<int32> AShop::Costs = { 10, 20 };
const FVector AShop::Door(7, 8, 9);

static FString Listed(const TArray<int32>& All)
{
	FString Line;
	for (const int32 One : All) Line += FString::Printf(TEXT("%d "), One);
	return Line.TrimEnd();
}

void AShop::Work()
{
	Constants();
	Texts();
	Changes();
	Numbers();
	Several();
	Chained();
}

void AShop::Constants()
{
	const FVector Lifted = Up * 3 + Side + Door;
	Say(FString::Printf(TEXT("up %.0f %.0f %.0f, yaw %.0f"), Lifted.X, Lifted.Y, Lifted.Z, Turned.Yaw));
	Say(FString::Printf(TEXT("most %d, reach %.1f, slots %d"), Tuning::Most, Tuning::Reach, Slots));
	int32 Sum = 0;
	float All = 0;
	for (const int32 One : Primes) Sum += One;
	for (const float Rate : Rates) All += Rate;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Sizes); I++) Sum += Sizes[I] * 10;
	Say(FString::Printf(TEXT("sum %d, rates %.1f, costs %s, has %d"), Sum, All, *Listed(Costs), Primes.Contains(3) ? 1 : 0));
	Say(FString::Printf(TEXT("wares %d %.1f, %.1f, %.0f"), Wares[0].Cost, Wares[1].Weight, Wares[2].Weight, Wares[2].Where.X));
	Say(FString::Printf(TEXT("strong %d %.1f %.0f, light %d %.2f"), Strong.Cost, Strong.Weight, Strong.Where.X, Light.Cost, Light.Weight));
	const FWare Plain;
	const FWare Named(TEXT("rope"));
	Say(FString::Printf(TEXT("plain %d %.1f %.0f, named %s %d"), Plain.Cost, Plain.Weight, Plain.Where.Z, *Named.Name, Named.Cost));
	Say(FString::Printf(TEXT("places %d, %.0f, spots %d %.1f"), Places.Num(), Places[2].Y, Spots[1].Row, Spots[0].Height));
}

void AShop::Texts()
{
	static const FString Own = TEXT("own");
	static constexpr int32 Steps[] = { 7, 8 };
	Say(FString::Printf(TEXT("%s %s %s %d"), Greeting, *Title, *Own, Steps[1]));
	for (const FString& One : Names) Say(One + Words[One.Len() % 2]);
	const int32 At = Names.Find(TEXT("bob"));
	Say(FString::Printf(TEXT("%s is %d of %d, last %s, %d"), *Names[At], At, Names.Num(), *Names.Last(), Names.IsValidIndex(3) ? 1 : 0));
}

void AShop::Changes()
{
	const int32 First = Count++;
	const int32 Second = Next();
	Say(FString::Printf(TEXT("first %d, second %d, now %d"), First, Second, Count));
	int32 A = 0, B = 0;
	A = B = 3;
	if ((A = B * 2) > 5 && ++B > 3) A++;
	Say(FString::Printf(TEXT("a %d, b %d"), A, B));
	while (A-- > 4) Kept.Add(A);
	int32 I = 0;
	Kept[I++] = 30;
	Kept[I++] = Kept[0] + 1;
	Kept[I] += 100;
	Say(FString::Printf(TEXT("a %d, kept %s, i %d"), A, *Listed(Kept), I));
	int32 Asked = 0;
	const bool bEither = false || Asked++ > 0 || (Asked = 10) > 5;
	const int32 Side1 = bEither ? Asked-- : Asked++;
	Say(FString::Printf(TEXT("either %d, side %d, asked %d"), bEither ? 1 : 0, Side1, Asked));
	float Part = 0;
	int32 Whole = 0;
	Part = Whole = static_cast<int32>(2.75f);
	do Whole += 2; while (--Asked > 7);
	Say(FString::Printf(TEXT("part %.2f, whole %d, asked %d"), Part, Whole, Asked));
}

// Those Unreal has a name for, and a C array of a function's own
void AShop::Numbers()
{
	const float Reached[] = { 3, 1.5f, 7 };
	int32 Order[2] = { 5, 4 };
	Swap(Order[0], Order[1]);
	Kept = { 1, 2, 3 };
	Swap(Kept[Next() % 3], Count);
	int32 Was = 9;
	Exchange(Kept[0], Was);
	const TArray<int32> Taken = MoveTemp(Kept);
	Say(FString::Printf(TEXT("%d, %s, has %d"), Was, *Listed(Taken), Kept.Num()));
	float Least = MAX_flt, Most = -MAX_flt;
	int32 First = TNumericLimits<int32>::Max();
	for (const float One : Reached)
	{
		Least = FMath::Min(Least, One);
		Most = FMath::Max(Most, One);
	}
	for (const int32 One : Order) First = FMath::Min(First, One);
	Say(FString::Printf(TEXT("least %.1f, most %.1f, first %d, ordered %d %d"), Least, Most, First, Order[0], Order[1]));
	Say(FString::Printf(TEXT("pi %.4f, half %.4f, two %.4f, double %.6f, near %d"), UE_PI, UE_HALF_PI, UE_TWO_PI, UE_DOUBLE_PI, FMath::Abs(0.00001f) < UE_KINDA_SMALL_NUMBER ? 1 : 0));
	Say(FString::Printf(TEXT("ints %d %d, bytes %d, lowest %d"), MAX_int32, MIN_int32, MAX_uint8, TNumericLimits<float>::Lowest() < -UE_BIG_NUMBER ? 1 : 0));
	Say(FString::Printf(TEXT("slanted %.3f %.0f %.0f, ahead %.0f"), Slanted.X, Slanted.Y, Slanted.Z, Ahead.X));
}

// Several names after one type
void AShop::Several()
{
	static constexpr int32 Left = 1, Right = 2;
	const FSpan Span;
	Say(FString::Printf(TEXT("wide %d, high %d, near %.0f, far %.0f, slow %.1f, fast %.1f"), Wide, High, Near.Y, Far.Z, Tuning::Slow, Tuning::Fast));
	Say(FString::Printf(TEXT("low %d, top %d, odds %d %d, even %d, left %d, right %d"), Low, Top, Odds[0], Odds[1], Even, Left, Right));
	Say(FString::Printf(TEXT("from %d, to %d, step %d, first %s, last %d"), Span.From, Span.To, Span.Step, *Span.First, Span.Last.Len()));
}

// One made of another: of its class's, its namespace's and its function's own, whatever else has the name
void AShop::Chained()
{
	static constexpr int32 Next = 5;
	static constexpr int32 After = Next + Slots;
	Say(FString::Printf(TEXT("twice %d, half %d, up %d, down %d, after %d"), Twice, Half, Uphill::Next, Downhill::Next, After));
}
