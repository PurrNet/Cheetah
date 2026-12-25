#include "Traces.h"

static const FVector From = FVector(0, 0, 0);
const FVector To = FVector(2000, 0, 0);

void ATracer::Think()
{
	if (Match::Tick() == 3) Lines();
	if (Match::Tick() == 4) Shapes();
	if (Match::Tick() == 5) Overlaps();
	if (Match::Tick() == 6) PastSome();
	if (Match::Tick() == 7) Kinds();
}

FString ATracer::Told(const TArray<FHitResult>& Hits)
{
	FString Said;
	for (const FHitResult& Hit : Hits)
	{
		const AThing* Thing = Cast<AThing>(Hit.GetActor());
		Said += FString::Printf(TEXT(" %d at %.0f%s"), Thing ? Thing->Number : 0, Hit.Location.X, Hit.bBlockingHit ? TEXT("!") : TEXT(""));
	}
	return Said;
}

void ATracer::Lines() const
{
	FHitResult Hit;
	bool bMet = Match::LineTrace(Hit, From, To, this);
	UE_LOG(LogTemp, Display, TEXT("line %d: %.0f"), bMet, Hit.Location.X);
	bMet = Match::LineTrace(Hit, From, To, this, ECC_Pawn);
	UE_LOG(LogTemp, Display, TEXT("line on Pawn %d: %.0f"), bMet, Hit.Location.X);
	bMet = Match::LineTraceForObjects(Hit, From, To, ECC_Pawn, this);
	UE_LOG(LogTemp, Display, TEXT("line for Pawns %d: %.0f %d"), bMet, Hit.Location.X, Hit.GetActor() != nullptr);
	bMet = Match::LineTraceForObjects(Hit, From, To, ECC_Vehicle);
	UE_LOG(LogTemp, Display, TEXT("line for Vehicles %d: %.0f"), bMet, Hit.Location.X);
	TArray<FHitResult> Hits;
	bMet = Match::LineTraceMulti(Hits, From, To, this);
	UE_LOG(LogTemp, Display, TEXT("lines %d:%s"), bMet, *Told(Hits));
	bMet = Match::LineTraceMulti(Hits, From, FVector(450, 0, 0), this); // Short of what blocks it
	UE_LOG(LogTemp, Display, TEXT("lines, none blocked %d:%s"), bMet, *Told(Hits));
	bMet = Match::LineTraceMultiForObjects(Hits, From, To, FCollisionObjectQueryParams::AllObjects, this);
	UE_LOG(LogTemp, Display, TEXT("lines for all %d:%s"), bMet, *Told(Hits));
	bMet = Match::LineTraceMultiForObjects(Hits, From, To, ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	UE_LOG(LogTemp, Display, TEXT("lines for two %d:%s"), bMet, *Told(Hits));
	if (!Match::LineTraceMultiForObjects(Hits, From, To, FCollisionObjectQueryParams(ECC_Vehicle)) && Hits.Num() == 0) UE_LOG(LogTemp, Display, TEXT("and none for vehicles"));
	if (bMet)
	{
		FHitResult Met; // What it met, which nothing here asks
		TArray<FHitResult> All;
		TArray<AThing*> Near;
		const bool bAny = Match::LineTrace(Met, From, To) && Match::LineTraceMulti(All, From, To);
		UE_LOG(LogTemp, Display, TEXT("each way %d, and near it %d"), bAny, Match::SphereOverlapActors(Near, FVector(450, 0, 0), 400));
	}
}

// On the channel of a kind of object, along what is Physics Only, Query Only for Pawns, Query Only for Vehicles, and solid: a
// trace meets what blocks the kind and may be asked, as Unreal's does
void ATracer::Kinds() const
{
	const FVector Start(0, 5000, 0), End(2000, 5000, 0);
	FHitResult Hit;
	TArray<FHitResult> Hits;
	TArray<AThing*> Glass;
	for (AThing* One : Match::FindAll<AThing>())
	{
		if (One->Number == 5) Glass.Add(One);
	}
	Match::LineTrace(Hit, Start, End, this, ECC_Pawn);
	const float Pawn = Hit.Location.X;
	Match::LineTrace(Hit, Start, End, this, ECC_Vehicle);
	const float Vehicle = Hit.Location.X;
	const bool bMet = Match::LineTrace(Hit, Start, End, this, ECC_WorldDynamic);
	UE_LOG(LogTemp, Display, TEXT("on Pawn %.0f, on Vehicle %.0f, on WorldDynamic %.0f %d"), Pawn, Vehicle, Hit.Location.X, bMet);
	const bool bShort = Match::LineTrace(Hit, Start, FVector(700, 5000, 0), this, ECC_WorldDynamic);
	UE_LOG(LogTemp, Display, TEXT("short of what is solid %d %.0f"), bShort, Hit.Location.X);
	Match::SphereTrace(Hit, Start, End, 50, this, ECC_Vehicle);
	const float Ball = Hit.Location.X;
	Match::SphereTrace(Hit, FVector(200, 5000, 0), End, 50, this, ECC_Pawn); // From inside the one that is Physics Only
	UE_LOG(LogTemp, Display, TEXT("ball on Vehicle %.0f, and on Pawn %.0f"), Ball, Hit.Location.X);
	Match::LineTrace(Hit, Start, End, Glass, ECC_Pawn);
	const float Past = Hit.Location.X;
	Match::LineTrace(Hit, Start, End, this);
	UE_LOG(LogTemp, Display, TEXT("past the glass on Pawn %.0f, and on Visibility %.0f"), Past, Hit.Location.X);
	Match::LineTraceMulti(Hits, Start, End, this, ECC_Vehicle);
	UE_LOG(LogTemp, Display, TEXT("lines on Vehicle:%s"), *Told(Hits));
	Match::LineTraceMultiForObjects(Hits, Start, End, FCollisionObjectQueryParams::AllObjects, this);
	UE_LOG(LogTemp, Display, TEXT("lines for all:%s"), *Told(Hits));
}

void ATracer::Shapes()
{
	FHitResult Hit;
	TArray<FHitResult> Hits;
	Match::SphereTrace(Hit, From, To, 50, this);
	UE_LOG(LogTemp, Display, TEXT("ball %.0f touches at %.0f"), Hit.Location.X, Hit.ImpactPoint.X);
	Match::SphereTrace(Hit, From, To, 0, this);
	UE_LOG(LogTemp, Display, TEXT("a ball of nothing %.0f"), Hit.Location.X);
	Match::BoxTrace(Hit, From, To, FVector(20, 20, 20), FRotator::ZeroRotator, this);
	UE_LOG(LogTemp, Display, TEXT("box %.0f"), Hit.Location.X);
	Match::BoxTrace(Hit, From, To, FVector(20, 20, 20), FRotator(0, 45, 0), this);
	UE_LOG(LogTemp, Display, TEXT("turned box %.0f"), Hit.Location.X);
	Match::CapsuleTrace(Hit, From, To, 30, 80, this);
	UE_LOG(LogTemp, Display, TEXT("capsule %.0f"), Hit.Location.X);
	const bool bUnder = Match::CapsuleTrace(Hit, FVector(0, 0, 160), FVector(2000, 0, 160), 30, 80, this); // Its foot is lower than the tops
	const bool bOver = Match::SphereTrace(Hit, FVector(0, 0, 160), FVector(2000, 0, 160), 30, this);
	UE_LOG(LogTemp, Display, TEXT("a capsule stands %d, where a ball goes over %d"), bUnder, bOver);
	Match::SphereTraceMulti(Hits, From, To, 50, this);
	UE_LOG(LogTemp, Display, TEXT("balls:%s"), *Told(Hits));
	Match::BoxTraceMulti(Hits, From, To, FVector(20, 20, 20), FRotator::ZeroRotator, this, ECC_Camera);
	UE_LOG(LogTemp, Display, TEXT("boxes on Camera:%s"), *Told(Hits));
	Match::CapsuleTraceMulti(Hits, From, To, 30, 80, this);
	UE_LOG(LogTemp, Display, TEXT("capsules:%s"), *Told(Hits));
	Match::SphereTraceForObjects(Hit, From, To, 50, ECC_WorldDynamic, this);
	UE_LOG(LogTemp, Display, TEXT("ball for WorldDynamic %.0f"), Hit.Location.X);
	Match::BoxTraceForObjects(Hit, From, To, FVector(20, 20, 20), GetActorRotation(), ECC_Pawn, this);
	UE_LOG(LogTemp, Display, TEXT("box for Pawns %.0f"), Hit.Location.X);
	Match::CapsuleTraceForObjects(Hit, From, To, 30, 80, FCollisionObjectQueryParams::AllDynamicObjects, this);
	UE_LOG(LogTemp, Display, TEXT("capsule for what moves %.0f"), Hit.Location.X);
	Match::SphereTraceMultiForObjects(Hits, From, To, 50, FCollisionObjectQueryParams::AllStaticObjects, this);
	Match::BoxTraceMultiForObjects(Hits, From, To, FVector(20, 20, 20), FRotator::ZeroRotator, ECC_Pawn, this);
	Match::CapsuleTraceMultiForObjects(Hits, From, To, 30, 80, FCollisionObjectQueryParams::AllDynamicObjects, this);
	UE_LOG(LogTemp, Display, TEXT("capsules for what moves:%s"), *Told(Hits));
}

void ATracer::Overlaps()
{
	Match::CapsuleOverlapActors(Kept, FVector(800, 0, 160), 30, 80, this);
	const int32 Stood = Kept.Num();
	Match::SphereOverlapActors(Kept, FVector(800, 0, 160), 30, this);
	UE_LOG(LogTemp, Display, TEXT("a capsule there meets %d, and a ball %d"), Stood, Kept.Num());
}

// By one of two, by a list, and by none of an empty one
void ATracer::PastSome()
{
	TArray<AThing*> Pawns, Glass, None;
	for (AThing* One : Match::FindAll<AThing>())
	{
		if (One->Number == 3) Pawns.Add(One);
		if (One->Number == 2) Glass.Add(One);
	}
	AThing* Pawn = Pawns[0];
	FHitResult Hit;
	TArray<FHitResult> Hits;
	Match::LineTrace(Hit, From, To, {this, Pawn});
	UE_LOG(LogTemp, Display, TEXT("past the pawn %.0f"), Hit.Location.X);
	Match::LineTrace(Hit, From, To, {Pawn});
	const float Alone = Hit.Location.X;
	Match::LineTrace(Hit, From, To, {});
	UE_LOG(LogTemp, Display, TEXT("past it alone %.0f, past nothing %.0f"), Alone, Hit.Location.X);
	Match::LineTrace(Hit, From, To, None, ECC_Pawn);
	const float First = Hit.Location.X;
	Match::LineTrace(Hit, From, To, Glass, ECC_Pawn);
	UE_LOG(LogTemp, Display, TEXT("a list of none %.0f, and past the glass %.0f"), First, Hit.Location.X);
	Match::SphereTrace(Hit, FVector(760, 0, 0), To, 50, Glass); // It starts in the pawn, which it goes out of
	UE_LOG(LogTemp, Display, TEXT("ball %.0f"), Hit.Location.X);
	Match::SphereTrace(Hit, From, To, 0, Pawns);
	UE_LOG(LogTemp, Display, TEXT("a ball of nothing %.0f"), Hit.Location.X);
	Match::BoxTraceMulti(Hits, From, To, FVector(20, 20, 20), FRotator::ZeroRotator, Glass);
	UE_LOG(LogTemp, Display, TEXT("boxes:%s"), *Told(Hits));
	Match::LineTraceMultiForObjects(Hits, From, To, FCollisionObjectQueryParams::AllObjects, Match::FindAll<AThing>());
	UE_LOG(LogTemp, Display, TEXT("lines for all but things:%s"), *Told(Hits));
	Match::SphereOverlapActors(Kept, FVector(450, 0, 0), 400);
	const int32 Near = Kept.Num();
	Match::SphereOverlapActors(Kept, FVector(450, 0, 0), 400, Glass);
	UE_LOG(LogTemp, Display, TEXT("a ball there meets %d, and %d past the glass"), Near, Kept.Num());
}
