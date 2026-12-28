#include "Gun.h"

void AGun::Tick(float Delta)
{
	Super::Tick(Delta);
	if (Seen) Seen->SetActorLocation(GetActorLocation()); // Its place is this machine's
	if (Lamp) Lamp->Lit++;
}

void AGun::Work()
{
	Ticks++;
	if (Muzzle) Fired = Muzzle->GetActorLocation() + Muzzle->GetActorForwardVector() * 10;
	if (Lift && Ticks <= 3) Lift->AddActorWorldOffset(FVector(0, 0, 5));
	if (Ticks == 3)
	{
		float Whole = 0;
		for (AActor* One : Path) Whole += One->GetActorLocation().X;
		ATargetPoint* Aims = Muzzle;
		AActor* First = Path[0];
		UE_LOG(LogTemp, Display, TEXT("fired %.0f %.0f %.0f, lift at %.0f, path %.0f, first worth %d"), Fired.X, Fired.Y, Fired.Z, Lift->GetActorLocation().Z, Whole, Worth[First]);
		UE_LOG(LogTemp, Display, TEXT("same %d, simulated %d, itself %d, far %.0f, stop %.0f"), Aims == Muzzle, Cast<ASimulatedActor>(Lift) != nullptr, Cast<ASimulatedActor>(this) != nullptr, Far(Muzzle, Lift), Stop.At->GetActorLocation().Y);
		UE_LOG(LogTemp, Display, TEXT("tagged %d %d"), Lift->ActorHasTag(TEXT("Lift")), Muzzle->ActorHasTag(TEXT("Lift")));
	}
	if (Ticks == 4) AttachToActor(Lift, FAttachmentTransformRules::KeepWorldTransform);
	if (Ticks == 5) Lift->AddActorWorldOffset(FVector(100, 0, 0));
	if (Ticks == 6) UE_LOG(LogTemp, Display, TEXT("carried to %.0f"), GetActorLocation().X);
	if (Ticks == 7) Path[1]->Destroy();
	if (Ticks == 8) UE_LOG(LogTemp, Display, TEXT("there %d %d"), IsValid(Path[0]), IsValid(Path[1]));
	if (Ticks == 9) Lift = nullptr;
}
