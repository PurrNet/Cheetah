#include "Bag.h"

int32 ABag::Total(const TMap<FString, int32>& Of)
{
	int32 All = 0;
	for (const TPair<FString, int32>& One : Of) All += One.Value;
	return All;
}

void ABag::Bump(TMap<FString, int32>& Of) { Of.Add(TEXT("bumped"), 1); }

int32 ABag::Next()
{
	Asked++;
	return Asked;
}

void ABag::Read()
{
	UE_LOG(LogTemp, Display, TEXT("read %d %d %d %d"), Scores.Num(), Scores[TEXT("ann")], Scores.FindRef(TEXT("none")), Scores.Contains(TEXT("bo")));
	UE_LOG(LogTemp, Display, TEXT("seen %d %d %d %d"), Seen.Num(), Seen.Contains(3), Seen.Contains(2), Stats.IsEmpty());
	// One with no name of its own holds each item once too
	UE_LOG(LogTemp, Display, TEXT("unnamed %d %d %d"), TSet<int32>({1, 2, 2}).Num(), TSet<int32>{4, 4}.Num(), TSet<int32>({Asked, Asked}).Union(Seen).Num());
	// One that isn't there is as its struct declares it
	UE_LOG(LogTemp, Display, TEXT("made %d"), Stats.FindRef(9).Wins);
}

void ABag::Change()
{
	Scores.Add(TEXT("cy"), 7);
	Scores.Emplace(TEXT("ann"), 6);
	Scores[TEXT("bo")] += 10;
	Scores.FindOrAdd(TEXT("di"))++;
	Scores.FindOrAdd(TEXT("di")) += 4;
	Stats.FindOrAdd(1).Wins += 1;
	Stats.Add(2, FBagStats{.Wins = 8, .Title = TEXT("two")});
	Stats.Add(3);
	Stats.FindOrAdd(2).Rounds.Add(5);
	Stats.FindOrAdd(4).Rounds.Add(6);
	Ores.Add(EOre::Gold, 1.5f);
	Ores[EOre::Gold] *= 2;
	Hits.Add(this, 4);
	Turns.Add(OwnerId, 3);
	Seen.Add(9);
	Seen.Add(1);
	Seen.Remove(3);
	UE_LOG(LogTemp, Display, TEXT("change %d %d %d %d"), Scores[TEXT("ann")], Scores[TEXT("bo")], Scores[TEXT("di")], Scores.Num());
	UE_LOG(LogTemp, Display, TEXT("stats %d %d %s %d %d %d"), Stats[1].Wins, Stats[2].Wins, *Stats[2].Title, Stats[3].Wins, Stats[2].Rounds[0], Stats[4].Wins);
	UE_LOG(LogTemp, Display, TEXT("others %.1f %d %d %d"), Ores[EOre::Gold], Hits[this], Turns.FindRef(OwnerId), Seen.Num());
	const int32 Gone = Scores.Remove(TEXT("cy"));
	Scores.Remove(TEXT("nobody"));
	if (Scores.Remove(TEXT("nobody")) == 0 && Scores.Remove(TEXT("di")) > 0) UE_LOG(LogTemp, Display, TEXT("gone %d left %d"), Gone, Scores.Num());
	TMap<FString, int32> Copy = Scores;
	Bump(Copy);
	Bump(Scores);
	Copy.Empty();
	UE_LOG(LogTemp, Display, TEXT("copy %d %d total %d"), Copy.Num(), Scores.Num(), Total(Scores));
	// What gives the key is worked out once
	Stats.FindOrAdd(Next()).Wins = 20;
	const int32 Then = Stats.FindRef(Next()).Wins;
	UE_LOG(LogTemp, Display, TEXT("once %d %d %d"), Asked, Stats[1].Wins, Then);
}

void ABag::Find()
{
	if (int32* Score = Scores.Find(TEXT("ann")))
	{
		*Score += 100;
		UE_LOG(LogTemp, Display, TEXT("found %d %d"), *Score, Scores[TEXT("ann")]);
	}
	if (const int32* None = Scores.Find(TEXT("none")))
	{
		UE_LOG(LogTemp, Display, TEXT("wrong %d"), *None);
	}
	else UE_LOG(LogTemp, Display, TEXT("none"));
	int32 Which = 2;
	FBagStats* Two = Stats.Find(Which);
	Which = 3; // The pointer stays where it was
	if (Two != nullptr && Two->Wins == 8)
	{
		Two->Wins--;
		Two->Rounds.Add(50);
	}
	UE_LOG(LogTemp, Display, TEXT("two %d %d three %d %d"), Stats[2].Wins, Stats[2].Rounds.Num(), Stats[3].Wins, Stats.Find(77) == nullptr);
}

void ABag::Loop()
{
	FString Order;
	for (const auto& Pair : Scores) Order += FString::Printf(TEXT("%s=%d "), *Pair.Key, Pair.Value);
	for (auto& Pair : Scores)
	{
		Pair.Value += 1;
		if (Pair.Value > 50) continue;
		Order += FString::FromInt(Pair.Value) + TEXT(" ");
	}
	for (auto& [Name, Score] : Scores) Score *= 2;
	for (const auto& [Name, Score] : Scores) Order += FString::FromInt(Score) + TEXT(" ");
	for (TPair<int32, FBagStats>& Pair : Stats) Pair.Value.Title += TEXT("!");
	for (const int32 One : Seen) Order += FString::FromInt(One) + TEXT(",");
	UE_LOG(LogTemp, Display, TEXT("%s '%s'"), *Order, *Stats[2].Title);
	TArray<FString> Names;
	Names.Add(TEXT("dropped"));
	Scores.GenerateKeyArray(Names);
	Scores.GenerateValueArray(Numbers);
	UE_LOG(LogTemp, Display, TEXT("arrays %d %s %d %d"), Names.Num(), *Names[0], Numbers.Num(), Numbers[1]);
}

void ABag::Refer()
{
	Rows.Add(FBagStats{.Wins = 1});
	Rows.Add(FBagStats{.Wins = 2});
	int32 At = 1;
	FBagStats& Row = Rows[At];
	At = 0; // It names the one it was made of
	Row.Wins += 10;
	Row.Rounds.Add(4);
	FBagStats& Made = Stats.FindOrAdd(30);
	Made.Wins++;
	int32& Wins = Made.Wins;
	Wins *= 2;
	for (FBagStats& One : Rows) One.Wins *= 3;
	for (int32& One : Numbers) One = 0;
	UE_LOG(LogTemp, Display, TEXT("refer %d %d %d %d %d"), Rows[0].Wins, Rows[1].Wins, Rows[1].Rounds.Num(), Stats[30].Wins, Numbers[0] + Numbers[1]);
	TMap<int32, int32> Local = { {1, 2} };
	Local[1]++;
	TSet<FString> Words;
	Words.Add(TEXT("a"));
	Words.Add(TEXT("a"));
	UE_LOG(LogTemp, Display, TEXT("local %d %d"), Local[1], Words.Num());
}

void ABag::Reach()
{
	for (ABag* One : Match::FindAll<ABag>()) if (One != this) Other = One;
	if (!IsValid(Other)) return;
	Other->Scores.Add(TEXT("reached"), 1);
	Other->Scores[TEXT("reached")] += 1;
	Other->Stats.FindOrAdd(50).Wins += 2;
	if (int32* Its = Other->Scores.Find(TEXT("reached"))) *Its *= 5;
	Other->Scores.Remove(TEXT("bo"));
	for (auto& Pair : Other->Stats) Pair.Value.Wins += 1;
	UE_LOG(LogTemp, Display, TEXT("reach %d %d %d"), Other->Scores[TEXT("reached")], Other->Stats[50].Wins, Other->Scores.Contains(TEXT("bo")));
	FTally T;
	T.Counts = Scores;
	Send(T);
}

int32 ABag::Win()
{
	Rows[0].Wins++;
	return Rows[0].Wins;
}

// Text and containers of what is in a container
void ABag::Nest()
{
	Teams.Add(FBagTeam{});
	Teams.Add(FBagTeam{});
	Teams[1].Players.Add(FBagStats{.Wins = 1});
	Teams[1].Players[0].Title += TEXT("a");
	Teams[1].Players[0].Wins += 4;
	Teams.Last().Kills.FindOrAdd(TEXT("x")) += 2;
	const int32 Went = Teams[1].Kills.Remove(TEXT("none"));
	// What gives an index is worked out once
	Teams[Next() - 2].Players.Add(FBagStats{.Wins = 9});
	Teams[1].Players[Next() - 3].Title += TEXT("b");
	UE_LOG(LogTemp, Display, TEXT("nest %s%s %d %d %d %d %d %d"), *Teams[1].Players[0].Title, *Teams[1].Players[1].Title, Teams[1].Players[0].Wins,
		Teams[1].Kills[TEXT("x")], Went, Teams[1].Players.Num(), Teams[0].Players.Num(), Asked);
	// What is written changes the same item
	Rows[0].Rounds.Add(Win());
	Rows[0].Title += FString::FromInt(Win());
	Rows[0].Rounds.Add(6);
	Rows[0].Rounds[1] = Win();
	UE_LOG(LogTemp, Display, TEXT("kept %d %d %d %s"), Rows[0].Wins, Rows[0].Rounds[0], Rows[0].Rounds[1], *Rows[0].Title);
}

void ABag::Hear(const FTally& T) { Heard = T.Counts.Num() * 100 + T.Counts.FindRef(TEXT("bumped")); }

void ABag::Run()
{
	if (GetActorLocation().X > 0)
	{
		if (Match::Tick() == 4) UE_LOG(LogTemp, Display, TEXT("heard %d"), Heard);
		if (Match::Tick() != 2) return;
		Read();
		Change();
		Find();
		Loop();
		Refer();
		Reach();
		Nest();
	}
}
