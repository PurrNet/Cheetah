#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Crowd.generated.h"

// Methods that each call all the others, as a big project's do by names that many classes have: what one is handed is looked
// for in all of them once, and not by each of the millions of ways through them
UCLASS()
class ACrowd : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Counts;
	UPROPERTY() int32 Total = 0;
	SIMULATE() void Step()
	{
		if (Counts.Num() == 0) Counts.Add(1);
		const int32& First = Counts[0];
		Ant(1, First);
		Total += First;
	}
	void Ant(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Bee(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Cat(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Dog(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Eel(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Fox(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Gnu(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Hen(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Ibis(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Jay(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Kite(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Kite(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Lark(Left - 1, Is);
	}
	void Lark(int32 Left, const int32& Is)
	{
		if (Left <= 0) return;
		Total += Is;
		Ant(Left - 1, Is);
		Bee(Left - 1, Is);
		Cat(Left - 1, Is);
		Dog(Left - 1, Is);
		Eel(Left - 1, Is);
		Fox(Left - 1, Is);
		Gnu(Left - 1, Is);
		Hen(Left - 1, Is);
		Ibis(Left - 1, Is);
		Jay(Left - 1, Is);
		Kite(Left - 1, Is);
	}
};
