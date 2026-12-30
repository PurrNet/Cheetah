// Several hundred of a class, whose ticks the match shares out between threads: what they write, read of each other and make

#include "Crowds.h"
#include "Scene.h"

using namespace Against;

namespace
{
	// So many of them in rows, 50 cm from each other. Watched are the first, the last and one between
	template <typename T>
	TArray<T*> Crowd(int32 Many, TFunctionRef<void(T&, int32)> Set = [](T&, int32) {}, const FString& Of = TEXT("Value"))
	{
		TArray<T*> All;
		for (int32 i = 0; i < Many; i++) All.Add(Put<T>(V(50 * (i % 20) - 500, 50 * (i / 20) - 500, 0), [&](T& Is) { Is.Which = i; Set(Is, i); }));
		for (const int32 i : { 0, Many / 3, Many - 1 }) Watch(FString::Printf(TEXT("the_%d"), i), All[i], Of);
		return All;
	}
}

CASES(crowds)
{
	LevelOfItsOwn(TEXT("write_text"), 2, TEXT("400 write themselves another name each tick."), [] { Crowd<ANamed>(400, [](ANamed&, int32) {}, TEXT("Value Said")); });
	LevelOfItsOwn(TEXT("write_in_pieces"), 2, TEXT("400 write a line anew each tick, a number at a time."), [] { Crowd<AScribe>(400, [](AScribe&, int32) {}, TEXT("Value Said")); });
	LevelOfItsOwn(TEXT("write_what_they_see"), 2, TEXT("300 trace along a row of posts and write down how far off each is, in a text of their own."), []
	{
		for (int32 i = 0; i < 5; i++) Block(TEXT("Cube"), V(600 + 100 * i, 0, 0), V(20, 2000, 100 + 60 * i));
		Crowd<ASeer>(300);
		From(2);
	});
	LevelOfItsOwn(TEXT("keep_lists"), 2, TEXT("400 add to a list and take from it."), [] { Crowd<AListed>(400); });
	Scene(TEXT("train"), 1, TEXT("Ten wagons, each of which goes a meter behind the one before it, whose tick is before its own."), []
	{
		AWagon* Last = nullptr;
		for (int32 i = 0; i < 10; i++)
		{
			Last = Put<AWagon>(V(-100 * i, 0, 0), [Last](AWagon& Is) { Is.Before = Last; });
			if (i == 0 || i == 1 || i == 9) Watch(FString::Printf(TEXT("wagon%d"), i), Last, TEXT("place"));
		}
	});
	Scene(TEXT("read_each_other"), 0.5, TEXT("400 each take the value of the one before them, which has ticked before them."), []
	{
		AAfter* Last = nullptr;
		Crowd<AAfter>(400, [&Last](AAfter& Is, int32) { Is.Before = Last; Last = &Is; });
	});
	Scene(TEXT("write_one"), 0.5, TEXT("300 each add to the value of one other."), []
	{
		AOneOfMany* Aim = Put<AOneOfMany>(V(0, 0, 200));
		Watch(TEXT("aim"), Aim, TEXT("Value"));
		Crowd<ASource>(300, [Aim](ASource& Is, int32) { Is.Aims = Aim; }, TEXT("Ticks"));
	});
	Scene(TEXT("make_and_destroy"), 1.5, TEXT("300 each make another now and then, which lives for 12 ticks."), []
	{
		Crowd<ASource>(300, [](ASource& Is, int32) { Is.bSparks = true; }, TEXT("Ticks"));
		WatchCount(TEXT("sparks"), ASpark::StaticClass());
	});
}
