#include "Crane.h"

ACargo::ACargo()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

ACrane::ACrane()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Hold = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hold"));
	Hold->SetupAttachment(RootComponent);
}

void ACrane::Work()
{
	Ticks++;
	if (Ticks == 1)
	{
		if (Which == 2) Hold->SetAngularSwing1Limit(ACM_Free, 0);
		Hold->SetConstrainedComponents(Crate->Box, NAME_None, Hook->Box, NAME_None);
		Match::Keep(this);
		Match::Keep(Hook);
		Match::Keep(Crate);
	}
	if (Ticks == 10 && Which == 3) Crate->Destroy();
	if (Ticks != 25 && Ticks != 60) return;
	const double Under = Crate ? Hook->GetActorLocation().Z - Crate->GetActorLocation().Z : 0.0;
	UE_LOG(LogTemp, Display, TEXT("%d at tick %d: the crate is %.0f under the hook, broken %d"), Which, Ticks, Under, Hold->IsBroken());
}
