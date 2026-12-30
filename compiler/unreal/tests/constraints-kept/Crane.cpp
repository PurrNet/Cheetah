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
	const int32 At = Match::Tick();
	if (At == (Which == 4 || Which == 5 ? 30 : Which == 7 ? 10 : 1))
	{
		if (Which == 2) Hold->SetAngularSwing1Limit(ACM_Free, 0);
		Hold->SetConstrainedComponents(Crate->Box, NAME_None, Hook->Box, NAME_None);
		if (Which != 5)
		{
			Match::Keep(this);
			Match::Keep(Hook);
			Match::Keep(Crate);
		}
	}
	if (At == 5 && Which == 7) GetWorldTimerManager().SetTimer(Due, this, &ACrane::LetGo, 5.f / 60.f);
	if (At == 10 && Which == 3) Crate->Destroy();
	if (At == 10 && Which == 6) Hook->Destroy();
	if (At == 20 && Which == 3) Hold->SetConstrainedComponents(Bare->Box, NAME_None, Hook->Box, NAME_None);
	if (At == 20 && Which == 6) Hold->SetConstrainedComponents(Crate->Box, NAME_None, nullptr, NAME_None);
	if (At != 25 && At != 45 && At != 60) return;
	const double Under = Crate ? GetActorLocation().Z - Crate->GetActorLocation().Z : 0.0;
	UE_LOG(LogTemp, Display, TEXT("%d at tick %d: the crate is %.0f under the crane, broken %d"), Which, At, Under, Hold->IsBroken());
}

void ACrane::LetGo()
{
	const bool Broken = Hold->IsBroken();
	Hold->BreakConstraint();
	UE_LOG(LogTemp, Display, TEXT("%d lets go at tick %d: broken %d, and then %d"), Which, Match::Tick(), Broken, Hold->IsBroken());
}
