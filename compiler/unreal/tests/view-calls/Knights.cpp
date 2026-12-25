#include "Knights.h"

void AKnight::Hurt(const FStruck& Struck)
{
	Hp -= Struck.Amount;
	PlayHit(Struck.Amount);
	if (Struck.Amount > 3) PlayHit(Struck.Amount, EBlow::Heavy);
	if (Rival) Rival->Cheer(0.5f, GetActorLocation());
	ABanner::Flash(Hp, GetActorLocation());
	if (Hp <= 0) Fall();
}

// A method simulated code calls sends them as a marked one does
void AKnight::Fall()
{
	PlayDeath();
	ABanner::Tolled(TEXT("a knight fell"));
	Said(TEXT("farewell"), Rival);
	Said(FString::Printf(TEXT("%d left"), Hp), nullptr, true, 2);
}

void AKnight::Work()
{
	if (Hp < 3) Glow();
	if (Hp > 8 && Rival) Rival->Send(FStruck{});
	Seen(OwnerId, GetActorRotation(), GetActorQuat(), FVector2D(1, 2), 3, 4, 0.5);
}

void APaladin::Pray()
{
	Glow();
	Blessed(Hp);
	if (Rival) Rival->Glow();
}

// This machine's: each is called as plain C++ here, and plays now
void AKnight::PlayHit(int32 Amount, EBlow Blow)
{
	HitSound->SetVolumeMultiplier(Blow == EBlow::Heavy ? 1.0f : Amount * 0.1f);
	HitSound->Play();
	Glow();
}

void AKnight::Cheer(float Loud, const FVector& At) { HitSound->SetVolumeMultiplier(Loud); }
void AKnight::PlayDeath() { Glowing = 0; }
void AKnight::Said(const FString& Words, AKnight* To, bool bLoud, int32 Times) { Glowing += Times; }
void AKnight::Glow() { Glowing = 1; }
void AKnight::Seen(FPlayerID By, FRotator Facing, FQuat Turn, FVector2D On, uint8 Step, int64 Stamp, double Exact) { Glowing = Step; }
void APaladin::Glow() { Super::Glow(); Glowing = 2; }
void APaladin::Blessed(int32 By) { Glowing += By; }
void ABanner::Flash(int32 Hp, FVector At) {}
void ABanner::Tolled(const FString& Words) {}

void AKnight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Glowing > 0) Glow();
	PlayHit(1);
	Hovered();
}

void AKnight::Hovered()
{
	Glowing = 0.5f;
}

void AKnight::Flinch(const FStruck& Struck)
{
	PlayHit(Struck.Amount, EBlow::Heavy);
	ABanner::Flash(Hp, GetActorLocation());
}
