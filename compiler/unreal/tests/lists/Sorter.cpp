#include "Sorter.h"

#include "Algo/Accumulate.h"
#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Algo/Copy.h"
#include "Algo/Count.h"
#include "Algo/Find.h"
#include "Algo/ForEach.h"
#include "Algo/IndexOf.h"
#include "Algo/MaxElement.h"
#include "Algo/MinElement.h"
#include "Algo/NoneOf.h"
#include "Algo/Reverse.h"
#include "Algo/Sort.h"
#include "Algo/Transform.h"

FStack ASorter::Stack(const TCHAR* Name, int32 Count, float Weight, ERank Rank)
{
	FStack Made;
	Made.Name = Name;
	Made.Count = Count;
	Made.Weight = Weight;
	Made.Rank = Rank;
	return Made;
}

void ASorter::Work()
{
	Plain();
	Asks();
	Sorts();
	Removes();
	Keeps();
	Algos();
	Maps();
	Sets();
	Walks();
	Actors();
}

void ASorter::Plain()
{
	Books = { 4, 8, 15, 16, 23, 42 };
	const int32 Last = Books.Pop();
	Books.Pop(EAllowShrinking::No);
	Say(FString::Printf(TEXT("pop %d, %d left, top %d, last but one %d"), Last, Books.Num(), Books.Top(), Books.Last(1)));
	Books.Push(5);
	Books += { 6, 7 };
	const TArray<int32> Same = Books;
	Books += Same;
	Show(TEXT("added"), Books);
	Books.RemoveAt(1, 3);
	Show(TEXT("cut"), Books);
	Books.RemoveAtSwap(0);
	Show(TEXT("swapped"), Books);
	Books.RemoveAtSwap(1, 2, EAllowShrinking::No);
	Show(TEXT("two swapped"), Books);
	Books.Insert({ 1, 2, 3 }, 1);
	const int32 At = Books.Insert(9, 0);
	Show(TEXT("inserted"), Books);
	TArray<int32> More;
	More.Init(3, 4);
	More.AddZeroed(2);
	Books.Insert(More, 2);
	Show(TEXT("more"), Books);
	int32 Where = -5;
	const bool bThere = Books.Find(3, Where);
	const int32 Was = Where;
	const bool bGone = Books.Find(77, Where);
	Say(FString::Printf(TEXT("at %d: %d %d, %d %d, last 3 at %d"), At, bThere ? 1 : 0, Was, bGone ? 1 : 0, Where, Books.FindLast(3)));
	Say(FString::Printf(TEXT("%d swapped"), Books.RemoveSwap(3)));
	Show(TEXT("no 3"), Books);
	const int32 One = Books.RemoveSingleSwap(9);
	Say(FString::Printf(TEXT("%d and %d"), One, Books.RemoveSingleSwap(99)));
	Show(TEXT("no 9"), Books);
	Books.Reserve(100);
	Books.Shrink();
	// How much room it has is nothing to the match. What working that out changes is done
	int32 Room = 2;
	Books.Reserve(Room++);
	Books.Reserve(Shelve());
	Scores.Reserve(Shelve() + Room);
	Seen.Empty(Shelve());
	Say(FString::Printf(TEXT("room %d, shelves %d"), Room, Shelves));
	Books.Reset(8);
	Say(FString::FromInt(Books.AddDefaulted(3)));
	Books.SetNumZeroed(4);
	Books.SetNum(5, EAllowShrinking::No);
	Show(TEXT("zeros"), Books);

	Stacks.Empty(4);
	FStack& First = Stacks.AddDefaulted_GetRef();
	First.Name = TEXT("coal");
	First.Count = 7;
	Stacks.Add_GetRef(Stack(TEXT("iron"), 2, 3, ERank::High)).Count++;
	Stacks.Emplace_GetRef().Name = TEXT("dust");
	Stacks.EmplaceAt(0, Stack(TEXT("gold"), 1, 9, ERank::High));
	ShowStacks(TEXT("stacks"));
}

void ASorter::Asks()
{
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	const int32 Over = 4;
	Say(FString::Printf(TEXT("first %d, last %d, none %d"), Books.IndexOfByPredicate([](int32 One) { return One == 8; }), Books.FindLastByPredicate([](int32 One) { return One == 8; }),
		Books.IndexOfByPredicate([Over](const int32& One) { return One == Over; })));
	Say(FString::Printf(TEXT("before 6: %d"), Books.FindLastByPredicate([&](int32 One) { return One > Over; }, 4)));
	if (Books.ContainsByPredicate([this](int32 One) { return One < Least; })) Say(TEXT("one is less"));
	Show(TEXT("over"), Books.FilterByPredicate([&](int32 One) { return One > Over; }));

	// What it reads may be what it counts
	int32 Asked = 0;
	const int32 Found = Books.IndexOfByPredicate([&Asked, this](int32 One)
	{
		Asked++;
		Hp += One;
		return One == 1;
	});
	Say(FString::Printf(TEXT("found %d, asked %d, %d"), Found, Asked, Hp));

	// Returns of its own, in loops of its own
	const int32 Prime = Books.IndexOfByPredicate([](int32 One) -> bool
	{
		if (One < 2) return false;
		for (int32 By = 2; By < One; By++)
		{
			if (One % By == 0) return false;
		}
		return One != 5 && One != 3;
	});
	Say(FString::Printf(TEXT("prime at %d"), Prime));

	if (FStack* Iron = Stacks.FindByPredicate([](const FStack& One) { return One.Name == TEXT("IRON"); }))
	{
		Iron->Count += 10;
		Iron->Marks.Add(4);
	}
	const FStack* None = Stacks.FindByPredicate([](const FStack& One) { return One.Count > 1000; });
	Say(None ? TEXT("there") : TEXT("not there"));
	Stacks.FindByPredicate([](const FStack& One) { return One.Marks.Num() > 0; })->Weight = 1.5f;
	ShowStacks(TEXT("iron"));
	if (const int32* Eight = Books.FindByKey(8)) Say(FString::FromInt(*Eight));

	// One a local keeps, called and handed on
	auto IsBig = [&](int32 One) { return One > Over; };
	auto Clamped = [](float X, float Most = 1) -> float
	{
		if (X > Most) return Most;
		return X;
	};
	const bool bBoth = IsBig(5) && !IsBig(4);
	Say(FString::Printf(TEXT("%d %d %.2f %.2f"), bBoth ? 1 : 0, Books.FindLastByPredicate(IsBig), Clamped(2.5f, 2), Clamped(2.5f)));
	auto Note = [&](const TCHAR* What, int32 Times)
	{
		for (int32 I = 0; I < Times; I++)
		{
			if (I == 2) return;
			Say(FString::Printf(TEXT("%s %d of %d"), What, I, Over));
		}
	};
	Note(TEXT("noted"), 1);
	{
		const int32 What = 100; // Not the one it's given
		Note(TEXT("again"), 5);
		Say(FString::FromInt(What));
	}
}

void ASorter::Sorts()
{
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	Books.Sort();
	Show(TEXT("sorted"), Books);
	Books.Sort(TGreater<>());
	Show(TEXT("greatest first"), Books);
	Books = { 5, 3, 8, 1, 9, 2, 7 };
	Books.Sort([](int32 A, int32 B) { return (A % 3) * 10 + A < (B % 3) * 10 + B; });
	Show(TEXT("by thirds"), Books);
	Books.StableSort([](const int32& A, const int32& B) { return A % 3 < B % 3; });
	Show(TEXT("stable"), Books);
	Books.Sort([this](int32 A, int32 B) { return Key(A) < Key(B); });
	Show(TEXT("by key"), Books);
	Names = { TEXT("pear"), TEXT("Apple"), TEXT("fig"), TEXT("Banana"), TEXT("cherry") };
	Names.Sort();
	ShowNames(TEXT("names"), Names);
	Names.Sort([](const FString& A, const FString& B) { return A.Len() < B.Len(); });
	Names.StableSort([](const FString& A, const FString& B)
	{
		const bool bA = A.Contains(TEXT("a")), bB = B.Contains(TEXT("a"));
		if (bA != bB) return bA;
		return A.Len() < B.Len();
	});
	Say(FString::Printf(TEXT("%s, %s"), *Names[0], *Names.Last()));
	Stacks.Sort([](const FStack& A, const FStack& B)
	{
		if (A.Rank != B.Rank) return A.Rank > B.Rank;
		return A.Name < B.Name;
	});
	ShowStacks(TEXT("by rank"));
	Stacks[0].Marks = { 3, 1, 2 };
	Stacks[0].Marks.Sort();
	Show(TEXT("marks"), Stacks[0].Marks);
	TArray<float> Local = { 0.5f, -1, 2 };
	Local.Sort();
	Say(FString::Printf(TEXT("%.1f %.1f"), Local[0], Local[2]));
}

void ASorter::Removes()
{
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	const int32 Gone = Books.RemoveAll([](int32 One) { return One > 7; });
	Say(FString::Printf(TEXT("%d gone"), Gone));
	Show(TEXT("small"), Books);
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	Books.RemoveAllSwap([](int32 One) { return One > 7; });
	Show(TEXT("small, swapped"), Books);
	Stacks.RemoveAll([this](FStack& One)
	{
		One.Count -= Least;
		return One.Count < 1;
	});
	ShowStacks(TEXT("used"));
	Stacks[0].Marks.RemoveAll([](int32 One) { return One == 1; });
	Show(TEXT("marks"), Stacks[0].Marks);
	if (Books.Num() > 2 && Books.RemoveAll([](int32 One) { return One == 1; }) > 0) Say(TEXT("the 1 is gone"));
	while (Books.RemoveAll([&](int32 One) { return One == Books.Num(); }) > 0) Show(TEXT("round"), Books);
}

void ASorter::Keeps()
{
	TArray<int32> Copy = Books;
	Copy.Add(1);
	Say(FString::Printf(TEXT("%d %d"), Copy == Books ? 1 : 0, Copy != Books ? 1 : 0));
	Copy.Pop();
	Say(FString::Printf(TEXT("%d %d"), Copy == Books ? 1 : 0, Copy != Books ? 1 : 0));
	const TArray<int32> Made(Copy);
	const TSet<int32> Once(Copy);
	Say(FString::Printf(TEXT("%d %d"), Made.Num(), Once.Num()));
}

void ASorter::Algos()
{
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	Say(FString::Printf(TEXT("%d %d %d"), Algo::AllOf(Books, [](int32 One) { return One > 0; }) ? 1 : 0, Algo::AnyOf(Books, [](int32 One) { return One > 9; }) ? 1 : 0,
		Algo::NoneOf(Books, [](int32 One) { return One > 9; }) ? 1 : 0));
	const int32 Eights = Algo::Count(Books, 8), Odd = Algo::CountIf(Books, [](int32 One) { return One % 2 == 1; });
	Say(FString::Printf(TEXT("%d %d, %d"), Eights, Odd, Algo::Accumulate(Books, 0)));
	Say(FString::Printf(TEXT("%d %d"), *Algo::MinElement(Books), *Algo::MaxElement(Books)));
	Say(FString::SanitizeFloat(Algo::TransformAccumulate(Stacks, &FStack::Weight, 0.0f)));
	Say(FString::FromInt(Algo::TransformAccumulate(Books, [](int32 One) { return One * One; }, 1, [](int32 A, int32 B) { return FMath::Max(A, B); })));
	TArray<FString> Of;
	Algo::Transform(Stacks, Of, [](const FStack& One) { return One.Name + TEXT("!"); });
	Algo::TransformIf(Stacks, Of, [](const FStack& One) { return One.Rank == ERank::High; }, &FStack::Name);
	Of.Sort();
	ShowNames(TEXT("names"), Of);
	TArray<int32> Few;
	Algo::CopyIf(Books, Few, [](int32 One) { return One < 4; });
	Show(TEXT("few"), Few);
	Algo::SortBy(Stacks, &FStack::Weight);
	ShowStacks(TEXT("by weight"));
	Algo::SortBy(Stacks, [](const FStack& One) { return One.Name; }, TGreater<>());
	ShowStacks(TEXT("by name, last first"));
	if (FStack* Heavy = Algo::MaxElementBy(Stacks, &FStack::Weight)) Heavy->Count = 50;
	if (const FStack* Light = Algo::MinElementBy(Stacks, [](const FStack& One) { return One.Weight; })) Say(Light->Name);
	if (FStack* Named = Algo::FindBy(Stacks, FString(TEXT("coal")), &FStack::Name)) Named->Count++;
	ShowStacks(TEXT("counted"));
	Say(FString::Printf(TEXT("%d %d"), Algo::IndexOf(Books, 9), Algo::IndexOfBy(Stacks, 50, &FStack::Count)));
	Algo::ForEach(Stacks, [](FStack& One) { One.Count *= 2; });
	Algo::Reverse(Stacks);
	ShowStacks(TEXT("turned"));
}

void ASorter::Maps()
{
	Scores = { { TEXT("ann"), 5 }, { TEXT("bo"), 9 }, { TEXT("cy"), 1 }, { TEXT("di"), 7 } };
	Scores.KeySort([](const FString& A, const FString& B) { return A > B; });
	TArray<FString> Keys;
	Scores.GetKeys(Keys);
	ShowNames(TEXT("by key"), Keys);
	Scores.ValueSort(TLess<int32>());
	Scores.GenerateKeyArray(Keys);
	ShowNames(TEXT("by value"), Keys);
	int32 Out = -1;
	const bool bThere = Scores.RemoveAndCopyValue(TEXT("bo"), Out), bNone = Scores.RemoveAndCopyValue(TEXT("nobody"), Out);
	Say(FString::Printf(TEXT("%d %d, %d, %d left"), bThere ? 1 : 0, bNone ? 1 : 0, Out, Scores.Num()));
	Say(FString::Printf(TEXT("%d %d"), Scores.FindOrAdd(TEXT("ed"), 30), Scores.FindRef(TEXT("nobody"), 4)));
	Scores.FindOrAdd(TEXT("ed"), 1) += 5;
	Scores.Add(TEXT("flo"), 2)++;
	Scores.Append(TMap<FString, int32>{ { TEXT("ann"), 100 }, { TEXT("gus"), 6 } });
	if (const FString* Who = Scores.FindKey(35)) Say(*Who);
	Say(FString::Printf(TEXT("%d %d %d"), Scores.FindAndRemoveChecked(TEXT("flo")), Scores[TEXT("ann")], Scores.FindKey(77) == nullptr ? 1 : 0));
	const TMap<FString, int32> High = Scores.FilterByPredicate([](const TPair<FString, int32>& One) { return One.Value > 6; });
	Say(FString::Printf(TEXT("%d of %d"), High.Num(), Scores.Num()));
}

void ASorter::Sets()
{
	Seen = { 1, 2, 3, 4 };
	const TSet<int32> Even = { 4, 2, 6 };
	Show(TEXT("either"), Seen.Union(Even).Array());
	Show(TEXT("both"), Seen.Intersect(Even).Array());
	Show(TEXT("first alone"), Seen.Difference(Even).Array());
	Show(TEXT("one of them"), Seen.SymmetricDifference(Even).Array());
	Say(FString::Printf(TEXT("%d %d"), Seen.Includes(Even) ? 1 : 0, Seen.Includes(TSet<int32>{ 1, 2 }) ? 1 : 0));
	bool bThere = false;
	Seen.Add(3, &bThere);
	const bool bHad = bThere;
	Seen.Add(8, &bThere);
	Seen.Append(TArray<int32>{ 9, 1 });
	Seen.Append(Even);
	Seen.Sort([](int32 A, int32 B) { return A > B; });
	Say(FString::Printf(TEXT("%d %d"), bHad ? 1 : 0, bThere ? 1 : 0));
	Show(TEXT("greatest first"), Seen.Array());
	Say(FString::FromInt(Algo::CountIf(Seen, [](int32 One) { return One > 3; })));
}

void ASorter::Walks()
{
	Books = { 5, 3, 8, 1, 9, 2, 8 };
	for (auto It = Books.CreateIterator(); It; ++It)
	{
		if (*It == 8) It.RemoveCurrent();
		else if (It.GetIndex() == 1) *It += 10;
	}
	Show(TEXT("walked"), Books);
	for (auto It = Stacks.CreateIterator(); It; ++It)
	{
		It->Count++;
		if (It->Name == TEXT("coal")) It.RemoveCurrentSwap();
	}
	ShowStacks(TEXT("walked"));
	int32 Sum = 0;
	for (auto It = Scores.CreateIterator(); It; ++It)
	{
		It.Value() += 1;
		Sum += It->Value;
		if (It.Key() == TEXT("ann") || It->Value > 30) It.RemoveCurrent();
	}
	Say(FString::Printf(TEXT("%d, %d left"), Sum, Scores.Num()));
	for (auto It = Seen.CreateIterator(); It; ++It)
	{
		if (*It % 2 == 0) It.RemoveCurrent();
	}
	Say(FString::FromInt(Seen.Num()));
	for (auto It = Scores.CreateConstIterator(); It; ++It) Say(FString::Printf(TEXT("%s %d"), *It.Key(), It.Value()));
}

void ASorter::Actors()
{
	for (int32 I = 0; I < Others.Num(); I++) Others[I]->Hp = 30 - I * 8;
	Others.Sort([](const ASorter& A, const ASorter& B) { return A.Hp < B.Hp; });
	Say(FString::Printf(TEXT("weakest %d"), Others[0]->Hp));
	Say(FString::FromInt(Algo::CountIf(Others, &ASorter::IsWeak)));
	Algo::SortBy(Others, &ASorter::Hp, TGreater<>());
	Say(FString::Printf(TEXT("strongest %d"), Others[0]->Hp));
	Others[0]->Books = { 3, 1, 2 };
	Others[0]->Books.Sort();
	Others[0]->Books.RemoveAll([](int32 One) { return One == 2; });
	Others[0]->Books.Insert({ 7, 8 }, 1);
	Show(TEXT("its own"), Others[0]->Books);
	Say(FString::FromInt(Others[0]->Books.IndexOfByPredicate([this](int32 One) { return One > Least; })));
	const int32 Weak = Others.RemoveAll([](const ASorter* One) { return One->IsWeak(); });
	Say(FString::Printf(TEXT("%d weak, %d left"), Weak, Others.Num()));
	Algo::ForEach(Others, [&](ASorter* One) { One->Hp += Weak; });
	int32 All = 0;
	for (ASorter* One : Others) All += One->Hp;
	Say(FString::FromInt(All));
	ASorter* First = Others[0];
	for (ASorter* One : { First, this }) One->Hp = 2;
	int32 Named = 0;
	for (const int32 One : { 3, Least, 5 }) Named = Named * 10 + One;
	for (const auto& One : { TEXT("a"), TEXT("b") }) Say(FString(One) + FString::FromInt(Named));
	Say(FString::Printf(TEXT("%d and %d"), Others[0]->Hp, Hp));
}
