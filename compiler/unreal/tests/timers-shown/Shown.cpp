#include "Shown.h"

void AShown::Start()
{
	GetWorldTimerManager().SetTimer(Burning, this, &AShown::Burn, 1, true);
	Many.Add(Burning);
}

void AShown::Step()
{
	BurningLeft = GetWorldTimerManager().GetTimerRemaining(Burning);
}

void AShown::Burn()
{
	Hp--;
}

void AShown::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(Blinking, this, &AShown::Blink, 0.5f, true); // Fine
	GetWorldTimerManager().SetTimer(Fading, this, &AShown::Fade, 0.5f, true); // Fine
	GetWorldTimerManager().SetTimer(Fading, this, &AShown::Burn, 0.5f, true);
	GetWorldTimerManager().SetTimer(Fading, this, &ThisClass::Step, 0.5f, true);
}

void AShown::Tick(float DeltaSeconds)
{
	const float Left = GetWorldTimerManager().GetTimerRemaining(Burning) + BurningLeft;
	GetWorldTimerManager().ClearTimer(this->Burning);
	GetWorldTimerManager().ClearTimer(Many[0]);
	GetWorldTimerManager().ClearTimer(Blinking); // Fine
	Burning.Invalidate();
	if (GetLifeSpan() < 1) SetLifeSpan(2);
	Destroy();
}

void AShown::Blink()
{
	if (Burning.IsValid()) SetActorHiddenInGame(true);
}

void AShown::Fade()
{
	Hp = 0;
}
