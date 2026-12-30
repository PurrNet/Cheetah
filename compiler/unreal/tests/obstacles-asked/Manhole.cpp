#include "Manhole.h"

AManhole::AManhole()
{
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Cover = CreateDefaultSubobject<UBoxComponent>(TEXT("Cover"));
	Cover->SetupAttachment(Hinge);
	Cover->bDynamicObstacle = true;
	Cover->SetAreaClassOverride(UNavArea_Null::StaticClass());
}

void AManhole::Ask(const TCHAR* What) const
{
	TArray<FVector> Corners;
	const EPathStatus Way = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners);
	UE_LOG(LogTemp, Display, TEXT("%s: %s"), What, Way == EPathStatus::Complete ? TEXT("there") : TEXT("no way"));
}

void AManhole::Work()
{
	switch (Steps++)
	{
	case 2:
		Ask(TEXT("shut"));
		Hinge->SetRelativeRotation(FRotator(0, 90, 0));
		break;
	case 5:
		Ask(TEXT("swung open"));
		Hinge->SetRelativeRotation(FRotator::ZeroRotator);
		break;
	case 8:
		Ask(TEXT("shut again"));
		SetActorRotation(FRotator(0, 90, 0));
		break;
	case 11:
		Ask(TEXT("the frame turned"));
		SetActorRotation(FRotator::ZeroRotator);
		SetActorScale3D(FVector(1, 0.5f, 1));
		break;
	case 14:
		Ask(TEXT("half as wide"));
		Destroy();
		break;
	default:
		break;
	}
}
