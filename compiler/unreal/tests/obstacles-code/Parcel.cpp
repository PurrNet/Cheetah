#include "Parcel.h"
#include "NavAreas/NavArea_Default.h"
#include "NavAreas/NavArea_Obstacle.h"

void AParcel::Ask(const TCHAR* What) const
{
	TArray<FVector> Corners;
	const EPathStatus Way = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners);
	float Length = 0;
	for (int32 i = 1; i < Corners.Num(); i++) Length += FVector::Dist(Corners[i - 1], Corners[i]);
	const int32 Dry = ~FMatchNavigation::MaskOf(Wet);
	const EPathStatus Kept = FMatchNavigation::FindPath(FVector(100, 500, 0), FVector(700, 500, 0), Corners, Dry);
	UE_LOG(LogTemp, Display, TEXT("%s: %s over %d cm, dry %s"), What, Way == EPathStatus::Complete ? TEXT("there") : TEXT("no way"), FMath::RoundToInt(Length),
		Kept == EPathStatus::Complete ? TEXT("too") : TEXT("not"));
}

void AParcel::Lie()
{
	if (Next)
	{
		FMatchMesh Top;
		Top.AddBox(FVector::ZeroVector, FVector(400, 400, 20));
		Lid = FMatchNavMesh::FromMesh(Top);
		FMatchNavigation::SetGround(this, Lid);
		FMatchNavigation::SetGround(Next, Lid, 20);
	}
}

void AParcel::Work()
{
	if (Next) return;
	switch (Steps++)
	{
	case 2:
		Ask(TEXT("nothing yet"));
		FMatchNavigation::SetObstacle(this, FMatchNavObstacle());
		break;
	case 5:
		Ask(TEXT("a crate"));
		Shape.BoxExtent = FVector(20, 150, 100);
		FMatchNavigation::SetObstacle(this, Shape);
		break;
	case 8:
		Ask(TEXT("a wall"));
		Wet = UNavArea_Obstacle::StaticClass();
		Shape.AreaClass = Wet;
		FMatchNavigation::SetObstacle(this, Shape);
		break;
	case 11:
		Ask(TEXT("a dear wall"));
		Shape.AreaClass = nullptr;
		FMatchNavigation::SetObstacle(this, Shape);
		break;
	case 14:
		Ask(TEXT("no area"));
		Shape.Shape = EMatchNavShape::Sphere;
		Shape.SphereRadius = 130;
		Shape.AreaClass = UNavArea_Null::StaticClass();
		FMatchNavigation::SetObstacle(this, Shape);
		break;
	case 17:
		Ask(TEXT("a ball"));
		Shape.Shape = EMatchNavShape::Capsule;
		Shape.CapsuleRadius = 80;
		Shape.CapsuleHalfHeight = 90;
		Shape.Center = FVector(0, 40, 0);
		FMatchNavigation::SetObstacle(this, Shape);
		break;
	case 20:
		Ask(TEXT("a pillar"));
		FMatchNavigation::RemoveObstacle(this);
		break;
	case 23:
		Ask(TEXT("taken away"));
		if (!Shape.AreaClass || Shape.AreaClass == Wet || Shape.AreaClass == nullptr) UE_LOG(LogTemp, Display, TEXT("which is wrong"));
		break;
	default:
		break;
	}
}
