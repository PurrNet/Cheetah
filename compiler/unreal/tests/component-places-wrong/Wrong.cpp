#include "Wrong.h"

void AWrong::Places()
{
	Muzzle->SetRelativeLocation(FVector(0, 0, 50), true);
	Muzzle->SetRelativeLocation();
	Muzzle->SetRelativeRotation(50.0f);
	Muzzle->GetComponentLocatoin();
	Muzzle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Muzzle->AttachToComponent(Eye, FAttachmentTransformRules::KeepRelativeTransform);
	Muzzle->GetSocketLocation(TEXT("Tip"));
	Light->SetIntensity(50);
	Eye->FieldOfView = 90;
	Muzzle = Eye;
	UBoxComponent* const Its = Cast<UBoxComponent>(Muzzle);
	AWrong* const Who = Muzzle;
	FindComponentByClass<UCameraComponent>();
}

void AWrong::Keeps()
{
	FKept Kept;
	Kept.Where = Muzzle;
}

void AWrong::Tell(USceneComponent* Which)
{
}
