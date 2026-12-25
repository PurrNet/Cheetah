#include "Rules.h"

void ATarget::Hurt(int32 Amount)
{
	if (!IsAlive()) return;
	Hp -= Amount;
	Hits++;
}

bool ATarget::IsAlive() const { return Hp > 0; }

void AChaser::Chase()
{
	ATarget* Best = nullptr;
	float Least = 1e12f;
	for (ATarget* One : Match::FindAll<ATarget>())
	{
		if (!One->IsAlive()) continue;
		const float Far = FVector::DistSquared(One->GetActorLocation(), GetActorLocation());
		if (Far < Least)
		{
			Least = Far;
			Best = One;
		}
	}
	Nearest = Best;
	if (!Nearest) return;
	const FVector Way = (Nearest->GetActorLocation() - GetActorLocation()).GetSafeNormal();
	SetActorLocation(GetActorLocation() + Way * Speed * Match::DeltaTime());
	if (Least < 10000) Nearest->Hurt(1);
}

FVector AFaller::Gravity() const { return FVector(0, 0, -980); }

void AFaller::Fall()
{
	Velocity += Gravity() * Match::DeltaTime();
	AddActorWorldOffset(Velocity * Match::DeltaTime());
	if (GetActorLocation().Z < 0)
	{
		FVector At = GetActorLocation();
		At.Z = 0;
		SetActorLocation(At);
		Velocity.Z = -Velocity.Z;
		Bounces++;
	}
}

void ATurner::Go()
{
	AddActorLocalRotation(FRotator(0, Turn * Match::DeltaTime(), 0));
	AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
}

void ARig::Flags()
{
	if (Kind != 3) return;
	int32 On = 0;
	for (AFlag* One : Match::FindAll<AFlag>())
	{
		const bool bIs = One->Number % 100 == Match::Tick() % 100;
		One->bOn = bIs;
		if (bIs) On++;
	}
	Count += On;
}

void ARig::Fill(FPlayerID Sender, int32 Which)
{
	Kind = Which;
	for (AFaller* One : Match::FindAll<AFaller>()) One->Destroy();
	for (ATurner* One : Match::FindAll<ATurner>()) One->Destroy();
	for (AChaser* One : Match::FindAll<AChaser>()) One->Destroy();
	for (ATarget* One : Match::FindAll<ATarget>()) One->Destroy();
	for (AFlag* One : Match::FindAll<AFlag>()) One->Destroy();
	if (Which == 0)
	{
		for (int32 I = 0; I < 1000; I++) Match::Spawn<AChaser>(FVector(I % 40 * 100, I / 40 * 100, 0));
		for (int32 I = 0; I < 200; I++) Match::Spawn<ATarget>(FVector(I % 20 * 200, I / 20 * 200, 50));
	}
	if (Which == 1) for (int32 I = 0; I < 10000; I++) Match::Spawn<AFaller>(FVector(I % 100 * 100, I / 100 * 100, I % 7 * 10));
	if (Which == 2) for (int32 I = 0; I < 10000; I++) Match::Spawn<ATurner>(FVector(I % 100 * 100, I / 100 * 100, 0));
	if (Which == 3)
	{
		for (int32 I = 0; I < 10000; I++)
		{
			AFlag* One = Match::Spawn<AFlag>(FVector(I, 0, 0));
			One->Number = I;
		}
	}
}
