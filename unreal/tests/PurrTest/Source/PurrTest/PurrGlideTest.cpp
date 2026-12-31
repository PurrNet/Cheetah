// What an Actor's own C++ sees of the match's decimals between two ticks: those in a variable, and in a struct in one,
// go from one tick's to the next's, and those in an array or a map are the last tick's

#include "PurrGlideTest.h"

#include "Engine/World.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

void AGauge::Read()
{
	Ticks++;
	Own.Heat = Ticks;
	Own.At = FVector(Ticks, 0, 5);
	if (!Many.Num())
	{
		Many.Add(Own);
		Kept.All.Add(Own);
	}
	Many[0] = Own;
	Kept.All[0] = Own;
	Kept.Best = Own;
	ByPlace.Add(4, Own);
}

void CheckGlides(UPurrMatch* Match, UWorld* World)
{
	AGauge* Its = World->SpawnActor<AGauge>();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a gauge builds"));
	for (int32 Frame = 0; Frame < 60 && Its->Ticks < 5; Frame++) Match->Advance(1 / 60.0f);
	int32 Between = 0, Wrong = 0, Late = 0;
	for (int32 Frame = 0; Frame < 80; Frame++) // Four a tick
	{
		Match->Advance(1 / 240.0f);
		for (const FReading* One : { &Its->Own, &Its->Kept.Best })
		{
			Between += FMath::Abs(One->Heat - FMath::RoundToFloat(One->Heat)) > 0.1f && FMath::Abs(One->At.X - FMath::RoundToDouble(One->At.X)) > 0.1;
			Wrong += One->Heat < Its->Ticks - 1 || One->Heat > Its->Ticks || !FMath::IsNearlyEqual(One->At.X, double(One->Heat), 1e-3) || One->At.Z != 5;
		}
		const FReading* const Listed[] = { Its->Many.GetData(), Its->Kept.All.GetData(), Its->ByPlace.Find(4) };
		for (const FReading* One : Listed)
		{
			Late += !One || One->Heat != Its->Ticks || One->At != FVector(Its->Ticks, 0, 5);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d of 160 looks at a variable were between two ticks, %d wrong; %d of 240 at an array or a map weren't the last tick's"), Between, Wrong, Late);
	Check(Between > 80 && !Wrong, TEXT("decimals in a variable, and in a struct in one, are shown between two ticks"));
	Check(!Late, TEXT("those in an array or a map are the last tick's, in a struct too"));
	Match->Stop();
	Its->Destroy();
}
