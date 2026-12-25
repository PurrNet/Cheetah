#include "Trap.h"

void ATrap::Spring()
{
	FMatchRewind Past;
	if (Match::Rewind(Past)) Watch(Past);
}

// The past is a value: kept over a wait, it's still what the player saw as it was asked for
FMatchTask ATrap::Watch(FMatchRewind Past)
{
	co_await Match::Wait(0.5f);
	FHitResult Hit;
	if (Past.LineTrace(Hit, FVector::ZeroVector, FVector(1000, 0, 0), this)) UE_LOG(LogTemp, Display, TEXT("something was at %.0f"), Hit.Distance);
}
