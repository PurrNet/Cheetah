#include "Wrong.h"

void AWrong::Assigns()
{
	Hinge = Hinges[0];
	Hinges[0] = Hinge;
	Hinges.Add(Hinge);
	Other->Hinge = nullptr;
	UPhysicsConstraintComponent* Held = Turned > 1 ? Hinge : Hinges[0]; // A local may be any of them
	Held->BreakConstraint();
}

void AWrong::Calls()
{
	Hinge->ConstraintInstance.SetAngularVelocityTarget(FVector(1, 0, 0));
	Hinge->SetLinearPlasticity(true, 1);
	Hinge->SetAngularVelocityTargt(FVector(1, 0, 0));
	Hinge->SetAngularSwing1Limit(ACM_Limited);
	Hinge->SetAngularSwing1Limit(LCM_Limited, 45);
	Hinge->SetAngularSwing1Limit(Turned > 1 ? ACM_Free : ACM_Locked, 45);
	Hinge->SetAngularDriveMode(Turned);
	Hinge->OnConstraintBroken.AddDynamic(this, &AWrong::Assigns);
	Hinge->ConstraintActor1 = this;
	Hinge->Turned = 3;
	ASimulatedActor* Actor = Hinge;
	AWrong* Same = Cast<AWrong>(Hinge);
	Match::Spawn<UPhysicsConstraintComponent>(FVector(0, 0, 0));
}

void AWrong::Holds()
{
	Hinge->SetConstrainedComponents(Box, NAME_None, Other, NAME_None);
	Hinge->SetConstrainedComponents(Box, TEXT("hand"), Other->Box, NAME_None);
	Hinge->SetConstrainedComponents(Box, NAME_None, Hinge, NAME_None);
	float Force, Torque;
	Hinge->GetConstraintForce(Force, Torque);
	Hinge->SetWorldLocation(FVector(0, 0, 0), true);
}

void AWrong::Finds()
{
	TArray<UOwnHinge*> Owns;
	GetComponents(Owns);
	for (UOwnHinge* One : Match::FindAll<UOwnHinge>()) One->BreakConstraint();
	TArray<AActor*> All;
	UGameplayStatics::GetAllActorsOfClass(this, UPhysicsConstraintComponent::StaticClass(), All);
}
