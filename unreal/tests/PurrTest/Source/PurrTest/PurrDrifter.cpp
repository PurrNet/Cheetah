#include "PurrDrifter.h"

#include "Kismet/GameplayStatics.h"

void ADrifter::Drift()
{
	Ticks++;
	Rule = 1;
}

void ADrifter::Hurry()
{
	Pace = 1;
}

void ADrifter::Restart(FPlayerID Sender)
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}
