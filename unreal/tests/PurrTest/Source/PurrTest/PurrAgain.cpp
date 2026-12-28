#include "PurrAgain.h"

#include "Engine/GameInstance.h"
#include "PurrMatch.h"
#include "PurrStops.h"

void AAgain::Turn()
{
	Turns++;
}

void AAgain::Restart(FPlayerID Sender)
{
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AStopper::StopNow(bool bAgain)
{
	PurrStops::Stop(bAgain);
}

void AStopper::BeginPlay()
{
	Super::BeginPlay();
	if (PurrStops::Opens) GetGameInstance()->GetSubsystem<UPurrMatch>()->Open(PurrStops::Opens);
}
