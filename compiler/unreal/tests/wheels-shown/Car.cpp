#include "Car.h"

void ACar::BeginPlay()
{
	Super::BeginPlay();
	FrontLeft->WheelRadius = 50;
	Rear[0]->ForwardFriction.Stiffness = 2;
}

void ACar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Hud->SetSpeed(FrontLeft->GetRPM());
	Hud->SetSize(FrontLeft->WheelRadius);
	if (Rear[1]->IsGrounded()) Dust->Activate();
	FrontLeft->SetDriveTorque(400);
	Rear[1]->SetBrakeTorque(1000);
	Steer(FrontLeft);
	UPurrWheelComponent* Last = Rear.Last();
	Last->ConfigureVehicleSubsteps(500, 8, 2);
	Last->GetRPM();
}
