#include "Marksman.h"

// The runner goes 100 cm a tick along y, so where the player sees it is behind where it is
void AMarksman::Fire()
{
	Steps++;
	if (Steps != 60 || !Target) return;
	const FVector Now = Target->GetActorLocation();
	for (int32 Behind = 0; Behind < 5; Behind++)
	{
		const FVector From(0, Now.Y - Behind * 100, 0);
		FMatchRewind Past;
		FHitResult Hit, Here;
		const bool bSeen = Match::Rewind(Past) && Shoot(Past, From, Hit);
		const bool bThere = Match::LineTrace(Here, From, From + FVector(2000, 0, 0), this);
		UE_LOG(LogTemp, Display, TEXT("%d behind: seen %d at %.0f, there %d at %.0f"), Behind, bSeen, Hit.ImpactPoint.X, bThere, Here.ImpactPoint.X);
	}
	Sweep(Now);
	Target->Body->SetEnableRewind(!Target->Body->IsRewindEnabled());
	UE_LOG(LogTemp, Display, TEXT("keeps %d hits %d"), Target->Body->IsRewindEnabled(), Target->Hits);
}

bool AMarksman::Shoot(const FMatchRewind& Past, const FVector& From, FHitResult& Hit) const
{
	return Past.LineTrace(Hit, From, From + FVector(2000, 0, 0), this) && Cast<ARunner>(Hit.GetActor());
}

// Each of the past's other forms, wide enough to find it wherever it was
void AMarksman::Sweep(FVector From)
{
	FMatchRewind Past;
	if (!Match::Rewind(Past)) return;
	FHitResult Hit;
	const FVector Start(0, From.Y - 150, 0), End(2000, From.Y - 150, 0);
	if (Past.SphereTrace(Hit, Start, End, 200, this)) UE_LOG(LogTemp, Display, TEXT("a sphere at %.0f"), Hit.Location.X);
	if (Past.BoxTraceForObjects(Hit, Start, End, FVector(20, 200, 20), FRotator::ZeroRotator, ECC_WorldDynamic)) UE_LOG(LogTemp, Display, TEXT("a box at %.0f"), Hit.Location.X);
	if (!Past.CapsuleTrace(Hit, Start + FVector(0, 0, 1000), End + FVector(0, 0, 1000), 30, 90, this, ECC_Pawn)) UE_LOG(LogTemp, Display, TEXT("no capsule, up there"));
	TArray<FHitResult> Hits;
	const bool bBlocked = Past.LineTraceMulti(Hits, Start + FVector(0, -2000, 0), End + FVector(0, -2000, 0), this);
	UE_LOG(LogTemp, Display, TEXT("a wall as it is: %d of %d at %.0f"), bBlocked, Hits.Num(), Hits.Num() ? Hits[0].ImpactPoint.X : 0);
	TArray<ARunner*> Near;
	if (Past.SphereOverlapActors(Near, FVector(1000, From.Y - 150, 0), 200, this))
	{
		for (ARunner* One : Near) One->Hits++;
	}
}
