#include "Changed.h"

void UFuel::ShowLeft(int32 Was, int32 Now)
{
	LeftShown = Now;
}

void AForge::ShowHp(int32 Was)
{
	Shows++;
	HpWas = Was;
}

void AForge::FlashHud()
{
	Flashes++;
}

void AForge::SaveHp(int32 Was, int32 Now)
{
	Saves++;
	Saved += Now - Was;
}

void AForge::ShowAim(const FVector& Was, const FVector& Now)
{
	AimsShown++;
	AimShown = Now - Was;
}

void AForge::ShowTarget(ASimulatedActor* Was, ASimulatedActor* Now)
{
	bTargetWas = Was != nullptr;
	TargetShown = Now;
}
