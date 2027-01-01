#include "Pack.h"
#include "EngineUtils.h"

AEnemy::AEnemy()
{
}

bool AEnemy::Hates(FPlayerID Player) const
{
	for (const FGrudge& One : Grudges)
		if (One.Against == Player) return true;
	return false;
}

bool AEnemy::HoldsAGrudge(const FPlayerID& Who)
{
	if (Mood == ETemper::Calm) return false;
	return Hates(Who) || Hits.Contains(Who);
}

float AEnemy::HowFar(const AQuarry* Quarry) const
{
	return FVector::Dist(GetActorLocation(), Quarry->GetActorLocation());
}

bool AEnemy::IsNear(FPlayerID Player) const
{
	if (IsValid(Prey) && Prey->OwnerId == Player) return true;
	for (AQuarry* Quarry : TActorRange<AQuarry>(GetWorld()))
	{
		if (Quarry->OwnerId != Player || !Quarry->IsAlive()) continue;
		const float Far = HowFar(Quarry);
		if (Far < Sight) return true;
	}
	const int32* Times = Hits.Find(Player);
	return Times && *Times > 2 && Match::Time() > 3.f;
}

void AEnemy::Count()
{
	if (ChasesMe(Target)) Predicted++;
}

void AEnemy::Tell()
{
	if (Match::Tick() != 2) return;
	const FPlayerID Nobody;
	UE_LOG(LogTemp, Display, TEXT("%.0f: counted %d, chases %d, a grudge %d, near %d"), GetActorLocation().X, Predicted, ChasesMe(Nobody) ? 1 : 0, HoldsAGrudge(Nobody) ? 1 : 0, IsNear(Nobody) ? 1 : 0);
}

void AEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	bShown = ChasesMe(Target);
}

bool AAlpha::ChasesMe(FPlayerID Player) const
{
	return bEveryones ? Player != FPlayerID() : Super::ChasesMe(Player);
}

// On this player's screen
bool AAlpha::SeenBy(FPlayerID Player) const
{
	const FPlayerCamera Cam = FPlayerCamera::Of(Player);
	const FVector To = GetActorLocation() - Cam.Location;
	if (To.Size() > 100000) UE_LOG(LogTemp, Display, TEXT("%.0f from the camera"), To.Size()); // A line in the log changes nothing
	return FVector::DotProduct(Cam.Rotation.Vector(), To.GetSafeNormal()) > 0.7f;
}
