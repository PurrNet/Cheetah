#include "Barrier.h"
#include "NavAreas/NavArea_Null.h"
#include "NavAreas/NavArea_Obstacle.h"

UTarComponent::UTarComponent()
{
	AreaClass = UNavArea_Obstacle::StaticClass();
}

ATarPit::ATarPit()
{
	Pool = CreateDefaultSubobject<USphereComponent>(TEXT("Pool"));
	RootComponent = Pool;
	Tar = CreateDefaultSubobject<UTarComponent>(TEXT("Tar"));
}

ABarrier::ABarrier()
{
	Leaf = CreateDefaultSubobject<UBoxComponent>(TEXT("Leaf"));
	Leaf->SetBoxExtent(FVector(20, 120, 100));
	Leaf->bDynamicObstacle = true;
	Leaf->SetAreaClassOverride(UNavArea_Null::StaticClass());
	Slab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Slab"));
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void ABarrier::Ask(const TCHAR* What, bool bLarge) const
{
	TArray<FVector> Corners;
	const EPathStatus Way = bLarge ? FMatchNavigation::For(TEXT("Large")).FindPath(FVector(100, 100, 0), FVector(100, 500, 0), Corners)
		: FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners);
	float Length = 0;
	for (int32 i = 1; i < Corners.Num(); i++) Length += FVector::Dist(Corners[i - 1], Corners[i]);
	UE_LOG(LogTemp, Display, TEXT("%s: %s over %d cm"), What, Way == EPathStatus::Complete ? TEXT("there") : TEXT("no way"), FMath::RoundToInt(Length));
}

// As a door's code does
void ABarrier::Close(bool bShut)
{
	Leaf->bDynamicObstacle = bShut;
	if (Leaf->bDynamicObstacle != bShut) UE_LOG(LogTemp, Display, TEXT("it isn't as it was set"));
}

void ABarrier::Work()
{
	switch (Steps++)
	{
	case 2:
		Ask(TEXT("shut"));
		Close(false);
		break;
	case 5:
		Ask(TEXT("open"));
		Leaf->bDynamicObstacle |= true;
		Leaf->SetUseSystemDefaultObstacleAreaClass();
		UE_LOG(LogTemp, Display, TEXT("its area is %s"), Leaf->GetDesiredAreaClass() == Kinds[1] ? TEXT("dear") : TEXT("another"));
		break;
	case 8:
		Ask(TEXT("dear"));
		Leaf->SetAreaClassOverride(Kinds[0]);
		break;
	case 11:
		Ask(TEXT("closed"));
		Leaf->SetCanEverAffectNavigation(!Leaf->CanEverAffectNavigation());
		break;
	case 14:
		Ask(TEXT("not its business"));
		Leaf->SetCanEverAffectNavigation(true);
		Leaf->SetRelativeLocation(FVector(0, 1000, 0));
		break;
	case 17:
		Ask(TEXT("moved off"));
		Leaf->SetRelativeLocation(FVector(0, 50, 0));
		Leaf->SetBoxExtent(FVector(20, 60, 100));
		break;
	case 20:
		Ask(TEXT("narrow"));
		Leaf->SetWorldScale3D(FVector(1, 3, 1));
		break;
	case 23:
		Ask(TEXT("wide again"));
		SetActorLocation(FVector(400, 1000, 0));
		break;
	default:
		Soak();
		Lift();
		break;
	}
}

// The pit's ground
void ABarrier::Soak()
{
	UNavModifierComponent* const Tar = Pit->Tar;
	switch (Steps - 1)
	{
	case 26:
		Ask(TEXT("beside dear tar"));
		Pit->FindComponentByClass<UNavModifierComponent>()->SetAreaClass(UNavArea_Null::StaticClass());
		break;
	case 29:
		Ask(TEXT("beside a hole"));
		Tar->SetNavigationRelevancy(false);
		break;
	case 32:
		Ask(TEXT("beside nothing"));
		Tar->SetNavigationRelevancy(true);
		Tar->AreaClass = Kinds[1];
		Tar->RefreshNavigationModifiers();
		break;
	case 35:
		Ask(TEXT("dear once more"));
		if (Tar->AreaClass) Tar->SetAreaClass(Tar->AreaClass == Kinds[1] ? Kinds[0] : nullptr);
		Tar->FailsafeExtent = FVector(20, 20, 20);
		Tar->bIncludeAgentHeight = false;
		break;
	case 38:
		Ask(TEXT("round its pool still"));
		Pit->Pool->SetSphereRadius(40);
		break;
	case 41:
		Ask(TEXT("a small pool"));
		Tar->SetAreaClass(nullptr);
		SetActorLocation(FVector(400, 100, 0));
		if (IsValid(Tar) && Tar->GetOwner() == Pit) UE_LOG(LogTemp, Display, TEXT("its extent is %s, and it's %s"), *Tar->FailsafeExtent.ToString(), Tar->bIncludeAgentHeight ? TEXT("tall") : TEXT("low"));
		break;
	default:
		break;
	}
}

// What's solid, on the one NavMesh that's made anew with it
void ABarrier::Lift()
{
	switch (Steps - 1)
	{
	case 44:
		Ask(TEXT("a slab in the large one's way"), true);
		Slab->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		break;
	case 47:
		Ask(TEXT("let through"), true);
		Slab->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		break;
	case 50:
		Ask(TEXT("asked for alone"), true);
		SetActorEnableCollision(false);
		break;
	case 53:
		Ask(TEXT("all of it off"), true);
		SetActorEnableCollision(true);
		break;
	case 56:
		Ask(TEXT("on again"), true);
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		break;
	case 59:
		Ask(TEXT("a vehicle stops there"), true);
		Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Overlap);
		break;
	case 62:
		Ask(TEXT("nobody does"), true);
		Body->SetCollisionResponseToAllChannels(ECR_Block);
		break;
	case 65:
		Ask(TEXT("all do"), true);
		Slab->SetCanEverAffectNavigation(false);
		break;
	case 68:
		Ask(TEXT("which is nobody's business"), true);
		break;
	default:
		break;
	}
}
