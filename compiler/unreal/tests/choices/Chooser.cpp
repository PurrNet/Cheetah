#include "Chooser.h"

void AChooser::Step()
{
	if (Said.Num() > 0 || bLent) return;
	if (!Other)
	{
		Other = Match::Spawn<ABigChooser>(FVector(100, 0, 0));
		Other->bLent = true;
		return;
	}
	Work();
	for (const FString& One : Said) UE_LOG(LogTemp, Display, TEXT("%s"), *One);
}

void AChooser::Work()
{
	Both();
	Sides();
	Rounds();
	Kept();
	Others();
}

void AChooser::Both()
{
	Is(TEXT("left says no"), Count > 5 && Take(1) > 0);
	Is(TEXT("left says yes"), Count == 0 && Take(1) > 0);
	Is(TEXT("or, already"), Count == 1 || Take(1) > 0);
	Is(TEXT("or, asked"), Count == 9 || Take(1) > 9);
	const bool bThree = (Take(1) > 9 && Take(10) > 0) || (Take(2) > 4 && Take(3) > 7);
	Is(TEXT("three"), bThree);
	Is(TEXT("not"), !(Count > 0 && Take(1) > 100));
	if (Count > 100 || Take(4) > 10) Say(TEXT("in"));
	else if (Take(5) > 0 && Take(6) > 0) Say(TEXT("else"));
	if (Count > 100 || Take(4) > 100) Say(TEXT("in"));
	else if (Take(5) > 0 && Take(6) > 0) Say(TEXT("else"));
	Is(TEXT("enough"), Enough());
	Is(TEXT("enough"), Enough());
	Is(TEXT("enough"), Enough());
	Count = Count > 0 && Take(1) > 0 ? 1 : 2;
	Is(TEXT("set"), true);
}

void AChooser::Sides()
{
	const int32 A = Count == 1 ? Take(1) : Take(2);
	const int32 B = Count == 1 ? Take(1) : Count > 1 ? Take(20) : Take(30);
	Say(FString::Printf(TEXT("%d %d"), A, B));
	Count > 5 ? Say(TEXT("many")) : Say(TEXT("few"));
	Count > 500 ? Say(TEXT("many")) : Say(TEXT("few"));
	const FString Way = Take(1) > 9 ? FString::Printf(TEXT("%d"), Take(1)) : FString(TEXT("none"));
	Say(Way);
	Say(FString::FromInt(Most()));
	Say(FString::FromInt(Most()));
	const float Half = Count > 0 ? 0.5f : Take(1);
	Say(FString::SanitizeFloat(Half));
}

void AChooser::Rounds()
{
	Count = 0;
	while (Take(1) < 4)
	{
		if (Count == 2) continue;
		Say(TEXT("round"));
	}
	while (Count < 100 && Take(30) < 90) Say(TEXT("again"));
	Count = 0;
	do
	{
		if (Count == 1) continue;
		if (Count == 3) break;
		Say(TEXT("done"));
	}
	while (Take(1) < 6);
	for (int32 I = 0; I < 5 && Take(I) < 12; I++) Say(FString::Printf(TEXT("for %d"), I));
	Count = 0;
	for (int32 I = 0; Take(1) < 6;)
	{
		I += 2;
		if (I == 4) continue;
		Say(FString::Printf(TEXT("for %d"), I));
	}
	for (int32 Up = 0; Up < 2; Up++)
	{
		int32 In = 0;
		while (Take(1) > 0 && In < 3)
		{
			In++;
			switch (In)
			{
			case 1: continue;
			case 2: Say(TEXT("two")); break;
			default: Say(TEXT("more")); break;
			}
			if (Up == 1) break;
		}
	}
}

void AChooser::Kept()
{
	Books = { 3, 1, 3, 2, 3 };
	int32 Gone = 0;
	while (Books.RemoveSingle(3) > 0) Gone++;
	Say(FString::Printf(TEXT("%d gone, %d left"), Gone, Books.Num()));
	if (Books.Num() > 1 && Books.AddUnique(2) == 1) Say(TEXT("there already"));
	if (Books.Num() > 1 && Books.AddUnique(7) == 2) Say(TEXT("put last"));
	Say(FString::FromInt(Books.Num() > 2 ? Books.Remove(2) : Books.Add(1)));
	Say(FString::FromInt(Books.Num() > 2 ? Books.Remove(2) : Books.Add(1)));
	while (Scores.FindOrAdd(TEXT("a")) < 3) Scores[TEXT("a")]++;
	Say(FString::FromInt(Scores[TEXT("a")]));
	if (Scores.Num() == 1 && Scores.FindOrAdd(TEXT("b")) == 0) Say(TEXT("a new one"));
	const bool bAny = Scores.Num() > 5 || Scores.Remove(TEXT("b")) > 0;
	Say(FString::Printf(TEXT("%d of them, %d"), Scores.Num(), bAny ? 1 : 0));

	FString Line = TEXT("Red,Green,Blue"), One, Rest;
	while (Line.Split(TEXT(","), &One, &Rest))
	{
		Say(One);
		Line = Rest;
	}
	Say(Line);
	if (Line.Len() == 4 && Line.RemoveFromStart(TEXT("Bl"))) Say(Line);
	if (Line.Len() == 4 || Line.RemoveFromEnd(TEXT("e"))) Say(Line);
}

void AChooser::Others()
{
	Count = 0;
	Other->Count = 0;
	Is(TEXT("small"), Count > 9 || Spend() > 1);
	Is(TEXT("big"), Other->Count == 0 && Other->Spend() > 1);
	Is(TEXT("big, asked already"), Other->Count == 0 && Other->Spend() > 1);
	Is(TEXT("both"), Take(1) > 0 && Other->Take(3) > 4 && Take(1) > 0);
	while (Other->Spend() < 12 && Take(1) < 9) Say(FString::FromInt(Other->Count));
	Say(FString::FromInt(Other ? Other->Spend() : Take(100)));
	Say(FString::FromInt(Other->Count));
}
