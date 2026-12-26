#include "Sweeps.h"

static FString Told(const TArray<FHitResult>& Hits)
{
	FString Said;
	for (const FHitResult& Hit : Hits)
	{
		const ASwept* Thing = Cast<ASwept>(Hit.GetActor());
		Said += FString::Printf(TEXT(" %d at %.0f"), Thing ? Thing->Number : 0, Hit.Location.X);
	}
	return Said;
}

void ASweeper::Think()
{
	if (Match::Tick() != 3) return;
	const FVector Here = GetActorLocation(), Far = Here + FVector(2000, 0, 0);
	FHitResult Hit;
	TArray<FHitResult> Hits;
	bool bMet = Match::ActorSweep(Hit, this, Here, Far);
	UE_LOG(LogTemp, Display, TEXT("met %d at %.0f, touching %.0f, normal %.0f, %.0f along"), bMet, Hit.Location.X, Hit.ImpactPoint.X, Hit.ImpactNormal.X, Hit.Distance);
	bMet = Match::ActorSweepMulti(Hits, this, Here, Far);
	UE_LOG(LogTemp, Display, TEXT("all %d:%s"), bMet, *Told(Hits));
	bMet = Match::ActorSweep(Hit, this, Here, Here + FVector(300, 0, 0));
	UE_LOG(LogTemp, Display, TEXT("short of it %d at %.0f"), bMet, Hit.Location.X);
	bMet = Match::ActorSweep(Hit, this, Here + FVector(0, 0, 500), Far + FVector(0, 0, 500)); // Over them all
	UE_LOG(LogTemp, Display, TEXT("from over them %d"), bMet);
	for (ASwept* Other : Match::FindAll<ASwept>())
	{
		if (Other->Number != 3) continue;
		bMet = Match::ActorSweep(Hit, Other, Other->GetActorLocation(), Here);
		UE_LOG(LogTemp, Display, TEXT("another's %d at %.0f"), bMet, Hit.Location.X);
	}
	UE_LOG(LogTemp, Display, TEXT("no Actor's %d, and it stays at %.0f"), Match::ActorSweep(Hit, nullptr, Here, Far), GetActorLocation().X);
}
