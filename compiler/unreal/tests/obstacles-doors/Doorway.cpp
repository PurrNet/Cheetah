#include "Doorway.h"

#include "NavAreas/NavArea_Default.h"
#include "NavAreas/NavArea_Null.h"

ADoorway::ADoorway()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Frame"));
	Leaf = CreateDefaultSubobject<UBoxComponent>(TEXT("Leaf"));
	Leaf->SetupAttachment(RootComponent);
	Leaf->SetRelativeLocation(FVector(0, 0, 100));
	Leaf->SetBoxExtent(FVector(20, 120, 100));
	Leaf->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Leaf->bDynamicObstacle = true;
	Leaf->SetAreaClassOverride(UNavArea_Null::StaticClass());
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

APallet::APallet()
{
	Load = CreateDefaultSubobject<UBoxComponent>(TEXT("Load"));
	Load->SetBoxExtent(FVector(30, 30, 40));
	Load->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Load;
	Modifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("Modifier"));
}

AVisitor::AVisitor()
{
	UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(30, 70);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
}

void AVisitor::Think()
{
	const FVector At = GetActorLocation();
	Farthest = FMath::Max(Farthest, float(At.X));
	if (Load) Nearest = FMath::Min(Nearest, float(FVector::Dist2D(At, Load->GetActorLocation())));
	if (CameAt || Path->GetMoveStatus() != EMoveStatus::Idle || Match::Tick() % 10) return;
	TArray<FVector> Corners;
	if (FMatchNavigation::FindPath(At, Goal, Corners) != EPathStatus::Complete) return;
	Went++;
	Path->MoveToLocation(Goal);
	Say(TEXT("sets off"));
}

void AVisitor::Arrived(const FMoveCompleted& Move)
{
	if (Path->DidMoveReachGoal()) CameAt = Match::Tick();
	Say(!CameAt ? TEXT("can't get on") : Load ? *FString::Printf(TEXT("went round it, %.0f cm off, and is there"), Nearest) : TEXT("is there"));
}

void AVisitor::Say(const FString& What) const
{
	const FVector At = GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("%d %s at %.0f %.0f, tick %d"), Lane, *What, At.X, At.Y, Match::Tick());
}

void ADowser::Feel()
{
	const int32 Row = Match::Tick() - 20;
	if (Row < 0 || Row >= Down) return;
	for (int32 i = 0; i < Across; i++)
	{
		const FVector At = GetActorLocation() + FVector(i * 10, Row * 10, 0);
		FVector On;
		const bool bAny = FMatchNavigation::Nearest(At, On) && FVector::Dist2D(At, On) < 5;
		const bool bPlain = bAny && FMatchNavigation::Nearest(At, On, FMatchNavigation::MaskOf(UNavArea_Default::StaticClass())) && FVector::Dist2D(At, On) < 5;
		Found.Add(bPlain ? 2 : bAny ? 1 : 0);
	}
}
