#include "Shown.h"

void AShown::Tick(float DeltaSeconds)
{
	const float Is = Hinge->GetCurrentSwing1();
	Hinge->SetAngularVelocityTarget(FVector(Is, 0, 0));
	Other->Hinge->BreakConstraint();
}

void AShown::BeginPlay()
{
	Super::BeginPlay();
	Hinge->OnConstraintBroken.AddDynamic(this, &AShown::Snaps);
}
