#include "Swell.h"
#include "Components/BoxComponent.h"

ASwell::ASwell()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	UBoxComponent* Side = CreateDefaultSubobject<UBoxComponent>(TEXT("Side"));
	Side->SetBoxExtent(FVector(50));
	Side->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Side->SetupAttachment(Box);
	Side->SetRelativeLocation(FVector(200, 0, 0));
}

AFeather::AFeather()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(20));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void ASwell::Step()
{
	const int64 Now = Match::Tick();
	if (Now > 30 && Now <= 60) SetActorScale3D(FVector::OneVector + (Grows - FVector::OneVector) * (float(Now - 30) / 30.0f));
	if (Now == 86) SetActorScale3D(FVector::ZeroVector);
}

void AFeather::Step()
{
	Ticks++;
	const int64 Now = Match::Tick();
	if (Now == 29 || Now == 85 || Now == 125) UE_LOG(LogTemp, Display, TEXT("%d: on block %d at %.0f"), int32(Now), On, GetActorLocation().Z);
}

void ABonnet::Step()
{
	if (Match::Tick() == 20) AttachToActor(On, FAttachmentTransformRules::KeepRelativeTransform);
}

void AToy::Step()
{
	const int64 Now = Match::Tick();
	if (Now == 30) SetActorScale3D(FVector(2));
	if (Now == 29 || Now == 125) UE_LOG(LogTemp, Display, TEXT("%d: the car at %.0f, on wheels of %.0f times %.0f"), int32(Now), GetActorLocation().Z, Wheel->GetWheelRadius(), GetActorScale3D().Z);
}
