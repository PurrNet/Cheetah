#include "Portcullis.h"

APortcullis::APortcullis()
{
	Bars = CreateDefaultSubobject<UBoxComponent>(TEXT("Bars"));
	Bars->bDynamicObstacle = true;
	Bars->SetAreaClassOverride(UNavArea_Null::StaticClass());
}

// Before the match is made
void APortcullis::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Bars->bDynamicObstacle = true;
	Mud->SetAreaClass(UNavArea_Null::StaticClass());
}

void APortcullis::Work()
{
	TArray<FVector> Corners;
	bWay = FMatchNavigation::FindPath(GetActorLocation(), FVector::ZeroVector, Corners) == EPathStatus::Complete;
	Bars->bDynamicObstacle = bWay;
	Mud->SetAreaClass(nullptr);
}

void APortcullis::BeginPlay()
{
	Super::BeginPlay();
	Unnamed->bDynamicObstacle = true;
	Sand->SetAreaClass(UNavArea_Null::StaticClass());
	Volume->SetAreaClass(UNavArea_Null::StaticClass());
}

void APortcullis::Shut(bool bShut)
{
	Bars->bDynamicObstacle = bShut;
	Bars->SetCanEverAffectNavigation(bShut);
}

void APortcullis::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bShown = Bars->bDynamicObstacle && Bars->CanEverAffectNavigation();
	Bars->SetVisibility(bShown);
	Mud->FailsafeExtent = FVector(20);
	Mud->SetAreaClass(nullptr);
	Shut(bShown);
}
