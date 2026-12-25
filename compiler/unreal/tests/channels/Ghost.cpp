#include "Ghost.h"
#include "Components/BoxComponent.h"

AGhost::AGhost()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	Box->SetGenerateOverlapEvents(true);
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

AScreen::AScreen()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetGenerateOverlapEvents(false);
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

AGate::AGate()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void AGhost::Step()
{
	Ticks++;
	if (Ticks == 30) UE_LOG(LogTemp, Display, TEXT("%s is at %.0f"), *Named, GetActorLocation().Z);
	if (Haunt == 1 && Ticks == 30) Fade(true);
	if (Haunt == 2 && Ticks == 30) Fade(true);
	if (Haunt == 2 && Ticks == 31) Fade(false);
	if (Haunt == 3 && Ticks == 40) Body->SetCollisionResponseToChannel(ECC_PhysicsBody, (ECR_Overlap));
	if (Haunt == 3 && Ticks == 50) Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	if (Ticks == 60) UE_LOG(LogTemp, Display, TEXT("%s is at %.0f after"), *Named, GetActorLocation().Z);
}
