#include "Shelf.h"

int32 AShelf::Next()
{
	Asked++;
	return Asked;
}

void AShelf::Change()
{
	FString Is;
	Books.Add(4);
	const int32 At = Books.Add(5);
	Books.Insert(3, 0);
	Books.Insert(9, 1);
	for (const int32 One : Books) Is += FString::FromInt(One) + TEXT(" ");
	UE_LOG(LogTemp, Display, TEXT("insert %sat %d"), *Is, At);
	UE_LOG(LogTemp, Display, TEXT("find %d %d %d"), Books.Find(5), Books.Find(77), Books.IndexOfByKey(9));
	if (Books.Find(77) == INDEX_NONE && Books.Find(4) != INDEX_NONE) UE_LOG(LogTemp, Display, TEXT("none"));
	Books.Swap(0, 3);
	UE_LOG(LogTemp, Display, TEXT("swap %d %d"), Books[0], Books[3]);
	Books.AddUnique(9);
	const int32 Had = Books.AddUnique(4);
	const int32 Fresh = Books.AddUnique(6);
	UE_LOG(LogTemp, Display, TEXT("unique %d %d of %d"), Had, Fresh, Books.Num());
	Books.Add(6);
	Books.Add(6);
	const int32 Gone = Books.Remove(6);
	const int32 One = Books.RemoveSingle(5);
	Books.Remove(1000);
	Books.RemoveSingle(1000);
	UE_LOG(LogTemp, Display, TEXT("gone %d %d left %d"), Gone, One, Books.Num());
	TArray<int32> More = {7, 8};
	More.Append(Books);
	Books.Append(More);
	Books.Append({1, 2});
	UE_LOG(LogTemp, Display, TEXT("append %d %d last %d"), More.Num(), Books.Num(), Books.Last());
	Books.SetNum(3);
	Books.SetNum(5);
	UE_LOG(LogTemp, Display, TEXT("set num %d last %d"), Books.Num(), Books.Last());
	Names.Add(TEXT("b"));
	Names.Insert(TEXT("a"), 0);
	Names.AddUnique(TEXT("a"));
	Names.Swap(0, 1);
	UE_LOG(LogTemp, Display, TEXT("names %s%s %d"), *Names[0], *Names[1], Names.Find(TEXT("a")));
	Near.AddUnique(this);
	Near.AddUnique(this);
	UE_LOG(LogTemp, Display, TEXT("near %d %d"), Near.Num(), Near.Find(this));
}

// What is in an item of an array, and what gives an item or an index worked out once
void AShelf::Inside()
{
	Rows.Add(FShelfRow{});
	Rows.Insert(FShelfRow{}, 0);
	Rows[0].Label = TEXT("first");
	Rows[1].Books.AddUnique(Next());
	Rows[1].Books.AddUnique(1);
	Rows[1].Books.Insert(Next(), 0);
	Rows[1].Books.Append({5, 5, 6});
	const int32 Gone = Rows[1].Books.Remove(5);
	Rows[1].Books.Swap(0, Next() - 1);
	Rows[0].Books.SetNum(2);
	UE_LOG(LogTemp, Display, TEXT("inside %d: %d %d %d, gone %d, asked %d, %d"), Rows[1].Books.Num(), Rows[1].Books[0], Rows[1].Books[1], Rows[1].Books[2], Gone, Asked, Rows[0].Books.Num());
	Rows.Swap(0, 1);
	UE_LOG(LogTemp, Display, TEXT("rows %s'%s' %d"), *Rows[1].Label, *Rows[0].Label, Rows[0].Books.Num());
	Rows[1].Room = 8;
	Rows.SetNum(4); // Each it makes is as its struct declares it
	UE_LOG(LogTemp, Display, TEXT("room %d %d of %d"), Rows[1].Room, Rows[3].Room, Rows.Num());
	Rows.SetNum(2);
	UE_LOG(LogTemp, Display, TEXT("room %d of %d"), Rows.Last().Room, Rows.Num());
}

void AShelf::Reach()
{
	for (AShelf* One : Match::FindAll<AShelf>()) if (One != this) Other = One;
	if (!IsValid(Other)) return;
	Other->Books.Add(1);
	const int32 At = Other->Books.AddUnique(2);
	Other->Books.AddUnique(1);
	Other->Books.Insert(1, 0);
	Other->Books.Append({1, 3});
	const int32 Gone = Other->Books.Remove(1);
	Other->Books.Swap(0, 1);
	UE_LOG(LogTemp, Display, TEXT("reach %d %d: %d, %d first %d"), At, Gone, Other->Books.Num(), Other->Books.Find(2), Other->Books[0]);
}

void AShelf::Run()
{
	if (GetActorLocation().X <= 0 || Match::Tick() != 2) return;
	Change();
	Inside();
	Reach();
}
