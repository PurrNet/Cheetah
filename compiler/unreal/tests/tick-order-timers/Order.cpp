#include "Order.h"
#include "Components/BoxComponent.h"

ASled::ASled()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

ADancer::ADancer()
{
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}
