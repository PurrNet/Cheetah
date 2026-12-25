#include "Lasts.h"

void AShell::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone at %d"), Number, Match::Tick());
}

void ASpark::Shorten()
{
	SetLifeSpan(0.05f);
	UE_LOG(LogTemp, Display, TEXT("%d: %.2f to go"), Number, GetLifeSpan());
}

void AGrenade::LifeSpanExpired()
{
	UE_LOG(LogTemp, Display, TEXT("%d: expired at %d, %.2f left"), Number, Match::Tick(), GetLifeSpan());
	Smoked++;
	if (Smoked == 1)
	{
		SetLifeSpan(0.1f);
		return;
	}
	Super::LifeSpanExpired();
}

void AGrenade::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone at %d"), Number, Match::Tick());
}

void AFlash::LifeSpanExpired()
{
	UE_LOG(LogTemp, Display, TEXT("%d: flash"), Number);
	Super::LifeSpanExpired();
}

void ALauncher::Step()
{
	Age++;
	if (Age == 2)
	{
		AShell* Fired = Match::Spawn<AShell>(GetActorLocation());
		Fired->Number = 10;
		Fired->SetLifeSpan(0.05f);
	}
	if (Age == 4 && IsValid(Watched))
	{
		UE_LOG(LogTemp, Display, TEXT("%d: it has %.2f"), Number, Watched->GetLifeSpan());
		Watched->SetLifeSpan(Watched->GetLifeSpan() + 0.1f);
		UE_LOG(LogTemp, Display, TEXT("%d: it has %.2f, and this %.2f"), Number, Watched->GetLifeSpan(), GetLifeSpan());
	}
	if (Age == 10) SetLifeSpan(0.05f);
	if (Age == 13) SetLifeSpan(0); // In the tick it would end in
	if (Age == 20) SetLifeSpan(0.01f);
}

void ALauncher::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone at %d"), Number, Match::Tick());
}
