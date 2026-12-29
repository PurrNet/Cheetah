#include "Lookout.h"

static bool HasGround(const FVector& At)
{
	FVector Ground;
	return FMatchNavigation::Nearest(At, Ground);
}

bool ALookout::Reaches(const FVector& From, const FVector& To)
{
	TArray<FVector> Corners;
	return FMatchNavigation::FindPath(From, To, Corners) == EPathStatus::Complete;
}

void ALookout::Look()
{
	const FVector Here = GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("%s, %s"), HasGround(Here) ? TEXT("on ground") : TEXT("no ground"), Reaches(Here, FVector::ZeroVector) ? TEXT("there") : TEXT("no way"));
}
