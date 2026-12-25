#include "Car.h"

void ACar::Drive()
{
	FrontLeft->SetSteerAngel(30);
	FrontLeft->SetThrottleInput(1);
	FrontLeft->SetSteerAngle();
	FrontLeft->SetSteerAngle(FVector(1, 0, 0));
	FrontLeft->SetRelativeLocation(FVector(0, 0, 10));
	FrontLeft->WheelRadius = 40;
	Slip = FrontLeft->WheelRadius;
	Slip = FrontLeft->Slip;
	Slip = FrontLeft->OwnerId.Id;
	FrontLeft->Destroy();
	FrontLeft->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	FrontLeft->SetCollisionResponseToChannel(Slip, ECR_Block);
	Match::Spawn<UPurrWheelComponent>(FVector(0, 0, 100));
	Other = FrontLeft;
	FrontLeft = Other;
	Other = Cast<ACar>(FrontLeft);
	FrontLeft = Cast<UPurrWheelComponent>(Other);
	FHitResult Hit;
	Match::LineTrace(Hit, FVector(0, 0, 100), FVector(0, 0, -100), FrontLeft);
	for (UFrontWheel* Wheel : Match::FindAll<UFrontWheel>()) Slip++;
	FrontLeft = FindComponentByClass<UFrontWheel>();
	TArray<UFrontWheel*> Fronts;
	GetComponents(Fronts);
	TArray<ACar*> Cars;
	GetComponents(Cars);
	FrontLeft->GetOwner()->SetSteerAngle(30);
}
