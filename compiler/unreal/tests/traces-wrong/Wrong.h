#pragma once

#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FHitResult Kept;
	UPROPERTY() int32 Pawns = 4;

	SIMULATE() void Think()
	{
		const FVector A(0, 0, 0), B(100, 0, 0);
		FHitResult Hit;
		TArray<FHitResult> Hits;
		TArray<AWrong*> Found;
		Match::LineTrace(Kept, A, B, this);
		Match::LineTrace(Hits, A, B, this);
		Match::LineTraceMulti(Hit, A, B, this);
		Match::LineTraceForObjects(Hit, A, B, Pawns, this);
		Match::LineTraceForObjects(Hit, A, B, ECC_Pawn, this, ECC_Pawn);
		Match::BoxTrace(Hit, A, B, 20, this);
		Match::SphereTrace(Hit, A, B);
		Match::LineTrace(Hit, A, B, this, Pawns);
		Match::LineTraceSingle(Hit, A, B, this);
		Match::CapsuleOverlapActors(Found, A, 30);
		Match::CapsuleOverlapActors(Hits, A, 30, 80);
		Match::LineTrace(Hit, A, B, Hits);
		Match::LineTrace(Hit, A, B, {this, Pawns});
		Match::ActorSweep(Hits, this, A, B);
		Match::ActorSweepMulti(Hits, A, B);
		Match::ActorSweep(Hit, Pawns, A, B);
	}
};
