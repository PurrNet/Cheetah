#include "Turnstile.h"

ATurnstile::ATurnstile()
{
	Plate = CreateDefaultSubobject<UBoxComponent>(TEXT("Plate"));
	Plate->SetBoxExtent(FVector(100, 100, 10));
	Plate->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Plate;
	Eye = CreateDefaultSubobject<UBoxComponent>(TEXT("Eye"));
	Eye->SetBoxExtent(FVector(100, 100, 50));
	Eye->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Eye->SetRelativeLocation(FVector(0, 0, 80));
	Eye->SetupAttachment(Plate);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

ADeafTurnstile::ADeafTurnstile()
{
	Eye->SetGenerateOverlapEvents(false);
}

ABystander::ABystander()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(40));
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	Box->SetGenerateOverlapEvents(true);
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void ATurnstile::Step()
{
	Ticks++;
	if (Ticks == 30 || Ticks == 50) Eye->SetGenerateOverlapEvents(!Eye->GetGenerateOverlapEvents());
	if (Ticks == 20 || Ticks == 40 || Ticks == 65 || Ticks == 80) UE_LOG(LogTemp, Display, TEXT("%d sees %d at %d, and generates events %d"), Number, In, Ticks, Eye->GetGenerateOverlapEvents());
}

void ATurnstile::Enter(const FTouched& Touch)
{
	if (!Touch.bSensor || !Cast<ABystander>(Touch.Other)) return;
	In++;
	if (Ticks > 20) UE_LOG(LogTemp, Display, TEXT("%d met one at %d"), Number, Ticks);
}

void ATurnstile::Leave(const FParted& Touch)
{
	if (!Touch.bSensor || !Cast<ABystander>(Touch.Other)) return;
	In--;
	if (Ticks > 20) UE_LOG(LogTemp, Display, TEXT("%d lost one at %d"), Number, Ticks);
}

void ABystander::Turn(UPrimitiveComponent* What, bool bOn)
{
	What->SetGenerateOverlapEvents(bOn);
}

void ABystander::Step()
{
	Ticks++;
	if (bHides && Ticks == 60) Box->SetGenerateOverlapEvents(false);
	if (bHides && Ticks == 70) Box->SetGenerateOverlapEvents(true);
	if (Wakes && Ticks == 75) Turn(Wakes->Eye, true);
}
