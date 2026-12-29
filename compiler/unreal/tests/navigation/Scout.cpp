#include "Scout.h"
#include "NavAreas/NavArea_Obstacle.h"

void AScout::Say(const FString& What, EPathStatus Status) const
{
	const TCHAR* Found = Status == EPathStatus::Complete ? TEXT("there") : Status == EPathStatus::Partial ? TEXT("as near as it gets") : TEXT("no way");
	UE_LOG(LogTemp, Display, TEXT("%s: %s, %d corners, last at %s"), *What, Found, Corners.Num(), *(Corners.Num() ? Corners.Last() : FVector::ZeroVector).ToString());
}

bool AScout::Sees(const FVector& There) const
{
	FVector Hit;
	return !FMatchNavigation::Raycast(GetActorLocation(), There, Hit);
}

void AScout::Look()
{
	const FVector From = GetActorLocation();
	Way = FMatchNavigation::FindPath(From, Goal, Corners);
	for (const FVector& Corner : Corners) UE_LOG(LogTemp, Display, TEXT("corner %s"), *Corner.ToString());
	Say(TEXT("anywhere"), Way);

	// Some areas alone, and all but some
	const int32 Slow = FMatchNavigation::MaskOf(UNavArea_Obstacle::StaticClass());
	Say(TEXT("not over the obstacle"), FMatchNavigation::FindPath(From, Goal, Corners, ~Slow));
	Say(TEXT("over it alone"), FMatchNavigation::FindPath(From, Goal, Corners, Slow));

	// Another of the project's agents: named here, kept, and one the match alone knows
	Say(TEXT("a large one"), FMatchNavigation::For(TEXT("Large")).FindPath(From, Goal, Corners));
	Big = FMatchNavigation::For(TEXT("large"));
	Say(TEXT("kept"), Big.FindPath(From, Goal, Corners));
	Say(TEXT("by a name it has"), FMatchNavigation::For(Kind).FindPath(From, Goal, Corners));
	Say(TEXT("a tiny one"), FMatchNavigation::For(*FString::Printf(TEXT("Tiny%d"), 1)).FindPath(From, Goal, Corners));
	Say(TEXT("the first by none"), FMatchNavigation::For(NAME_None).FindPath(From, Goal, Corners));

	FVector Ground;
	if (FMatchNavigation::Nearest(FVector(400, 400, 90), Ground)) UE_LOG(LogTemp, Display, TEXT("nearest %s"), *Ground.ToString());
	if (FMatchNavigation::Nearest(FVector(400, 400, 90), Ground, Slow)) UE_LOG(LogTemp, Display, TEXT("nearest of the obstacle %s"), *Ground.ToString());
	if (FMatchNavigation::For(TEXT("Large")).Nearest(Goal, Ground)) UE_LOG(LogTemp, Display, TEXT("nearest of the large one's %s"), *Ground.ToString());
	const bool bBlocked = FMatchNavigation::Raycast(From, Goal, Stop);
	UE_LOG(LogTemp, Display, TEXT("%s at %s"), bBlocked ? TEXT("stopped") : TEXT("clear"), *Stop.ToString());
	UE_LOG(LogTemp, Display, TEXT("sees the corner %s, and the goal %s"), Sees(FVector(150, 150, 0)) ? TEXT("yes") : TEXT("no"), Sees(Goal) ? TEXT("yes") : TEXT("no"));
	if (Big.Raycast(From, FVector(100, -300, 0), Stop)) UE_LOG(LogTemp, Display, TEXT("the large one's ends at %s"), *Stop.ToString());
	FMatchNavigation::FindPath(From, Goal, Corners);
}

void AScout::Walk()
{
	if (Steps + 1 >= Corners.Num()) return;
	Steps++;
	SetActorLocation(Corners[Steps]);
	UE_LOG(LogTemp, Display, TEXT("at %s"), *GetActorLocation().ToString());
}
