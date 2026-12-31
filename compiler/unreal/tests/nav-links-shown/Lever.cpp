#include "Lever.h"

ALever::ALever()
{
	Ladder = CreateDefaultSubobject<UNavLinkCustomComponent>(TEXT("Ladder"));
	Ladder->SetEnabled(false); // What it's made with
}

void ALever::Work()
{
	Gate->SetSmartLinkEnabled(Match::Tick() % 60 < 30);
	Ladder->SetEnabled(Gate->IsSmartLinkEnabled());
}

void ALever::BeginPlay()
{
	Super::BeginPlay();
	Unnamed->SetSmartLinkEnabled(false);
	Rope->SetEnabledArea(nullptr);
}

void ALever::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bShown = Gate->IsSmartLinkEnabled() && Ladder->IsEnabled(); // To read it is fine
	Gate->SetSmartLinkEnabled(true);
	Ladder->SetLinkData(FVector(0), FVector(100, 0, 0), ENavLinkDirection::BothWays);
	Shut(bShown);
}

void ALever::Shut(bool bShut)
{
	Gate->SetSmartLinkEnabled(!bShut);
}
