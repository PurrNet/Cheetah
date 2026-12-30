#include "Tollgate.h"
#include "Components/BoxComponent.h"

ATollgate::ATollgate()
{
	UBoxComponent* Bars = CreateDefaultSubobject<UBoxComponent>(TEXT("Bars"));
	Bars->SetBoxExtent(FVector(20, 100, 100));
	Bars->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Bars;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void ATollgate::Ask(const TCHAR* What) const
{
	TArray<FVector> Corners;
	const EPathStatus Way = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners);
	UE_LOG(LogTemp, Display, TEXT("%s: %s"), What, Way == EPathStatus::Complete ? TEXT("there") : TEXT("no way"));
}

void ATollgate::Work()
{
	switch (Steps++)
	{
	case 2:
		Ask(TEXT("shut"));
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		break;
	case 5:
		Ask(TEXT("open to who walks"));
		Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
		break;
	case 8:
		Ask(TEXT("and to who drives"));
		Body->SetCollisionResponseToAllChannels(ECR_Block);
		break;
	case 11:
		Ask(TEXT("shut again"));
		break;
	default:
		break;
	}
}
