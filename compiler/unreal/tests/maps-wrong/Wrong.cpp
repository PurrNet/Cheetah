#include "Wrong.h"

void AWrong::Run()
{
	Near.Add(1.5f, 2);
	Spots.Add(FSpot{}, 2);
	Places.Add(FVector::ZeroVector);
	Meshes.Add(TEXT("a"), nullptr);
	Scores.Add(TEXT("a"), FVector::ZeroVector);
	Scores.Add(1, 2);
	Scores = {1, 2};
	Scores.KeySort([](const FString& A) { return A.IsEmpty(); });
	Seen.FindOrAdd(3);
	for (auto It = Scores.CreateIterator(); It; It.RemoveCurrent()) { }
	for (auto It = Seen.CreateIterator(); It; ++It) It.Value();
	Scores.Compact(1);
	Seen.Union(Numbers);
	if (Seen == Seen) Numbers.Empty();
	for (const auto& Pair : Scores) Pair.Value = 1;
	for (auto& Pair : Scores) Pair.Key = TEXT("b");
	for (auto& [Key, Value] : Numbers) Value = 1;
	for (const int32 One : Seen) One = 1;
	TPair<FString, int32> Best;
	Scores.GenerateKeyArray(Numbers);
	Kept = Scores.Find(TEXT("a"));
	int32* Found = Scores.Find(TEXT("a"));
	Found = nullptr;
	Scores.Find(TEXT("a")) = nullptr;
}
