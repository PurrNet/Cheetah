#include "Block.h"
#include "Components/BoxComponent.h"

ABlock::ABlock()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void ABlock::Step()
{
	Ticks++;
	if (Ticks == 120) UE_LOG(LogTemp, Display, TEXT("a block at %.0f rests at %.0f"), GetActorLocation().X, GetActorLocation().Z);
}

void ABuilder::Build()
{
	Ticks++;
	if (Ticks == 100) // Too late for its block to say where it rests: the rig's two say it
	{
		ABlock* Big = Match::Spawn<ABlock>(FVector(0, 500, 300));
		Big->SetActorScale3D(FVector(2));
	}
}
