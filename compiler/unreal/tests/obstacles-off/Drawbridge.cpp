#include "Drawbridge.h"
#include "Components/BoxComponent.h"

ADrawbridge::ADrawbridge()
{
	UBoxComponent* Deck = CreateDefaultSubobject<UBoxComponent>(TEXT("Deck"));
	Deck->SetBoxExtent(FVector(20, 100, 100));
	Deck->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Deck;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void ADrawbridge::Ask(const TCHAR* What) const
{
	TArray<FVector> Corners;
	const EPathStatus Way = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners);
	UE_LOG(LogTemp, Display, TEXT("%s: %s"), What, Way == EPathStatus::Complete ? TEXT("there") : TEXT("no way"));
}

void ADrawbridge::Work()
{
	switch (Steps++)
	{
	case 2:
		Ask(TEXT("up"));
		SetActorEnableCollision(false);
		break;
	case 5:
		Ask(TEXT("down"));
		SetActorEnableCollision(true);
		break;
	case 8:
		Ask(TEXT("up again"));
		break;
	default:
		break;
	}
}
