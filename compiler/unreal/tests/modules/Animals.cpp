#include "Animals.h"

void FLeash::Step(ASimulatedActor* Owner)
{
	Pull.Step();
	if (!Pull.Use()) return;
	Last = Owner;
	Pulls++;
	if (Pulls == 1) Home = Owner->GetActorLocation();
	Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0, 0, 100));
	if (ADog* Dog = Cast<ADog>(Owner)) Dog->Pulled++;
	if (Pulls > 9) Owner->Destroy();
}

void ADog::Step()
{
	Bark.Step();
	if (Bark.Use()) Barks++;
	for (FCooldown& Trick : Tricks)
	{
		Trick.Step();
		if (Trick.Scratch(1) > 3)
		{
			Trick.Use();
			Trick.Scratch(Trick.Scratch(-3)); // Handed what its own call gives, which changes it first
		}
	}
	Leash.Step(this);
}

void ACat::Step()
{
	Nap.Step();
	if (Nap.Use()) Leash.Step(this);
}
