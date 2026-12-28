#include "PurrAgain.h"

#include "Engine/GameInstance.h"
#include "PurrMatch.h"
#include "PurrStops.h"

void AStopper::StopNow(bool bAgain)
{
	PurrStops::Stop(bAgain);
}

void AStopper::BeginPlay()
{
	Super::BeginPlay();
	if (PurrStops::Opens) GetGameInstance()->GetSubsystem<UPurrMatch>()->Open(PurrStops::Opens);
}
