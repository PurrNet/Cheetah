#include "Island.h"

#include "Components/SphereComponent.h"

AIsland::AIsland()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

ABoulder::ABoulder()
{
	USphereComponent* Shape = CreateDefaultSubobject<USphereComponent>(TEXT("Shape"));
	Shape->InitSphereRadius(50);
	Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
	RootComponent = Shape;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

float AIsland::Height(int32 X, int32 Y)
{
	return X == 4 && Y == 4 ? 100 : 0;
}

void AIsland::Build()
{
	TArray<float> Heights;
	for (int32 Y = 0; Y <= 8; ++Y)
	{
		for (int32 X = 0; X <= 8; ++X)
		{
			Heights.Add(Height(X, Y));
		}
	}
	Ground.AddGrid(FVector::ZeroVector, FVector2D(1600, 1600), FIntPoint(8, 8), Heights);
	const int32 Gone = Ground.Weld(0.1f);
	Triangles = Ground.TriangleCount();
	const FBox Bounds = Ground.GetBounds();
	Middle = Bounds.GetCenter();
	UE_LOG(LogTemp, Display, TEXT("ground %d triangles, %d points, %d welded, middle %s, extent %s, size %s, top %.0f, %d"), Triangles, Ground.Vertices.Num(), Gone, *Middle.ToString(),
		*Bounds.GetExtent().ToString(), *Bounds.GetSize().ToString(), Bounds.Max.Z, Bounds.IsValid ? 1 : 0);
	const FVector Up = FVector::CrossProduct(Ground.Vertices[Ground.Indices[1]] - Ground.Vertices[Ground.Indices[0]], Ground.Vertices[Ground.Indices[2]] - Ground.Vertices[Ground.Indices[0]]);
	UE_LOG(LogTemp, Display, TEXT("its first faces up %d, and its first normal is %s"), Up.Z > 0, *Ground.Normals[0].ToString());
	Body->SetMesh(Ground);
	Nav = FMatchNavMesh::FromMesh(Ground);
	Shapes();
}

void AIsland::Shapes()
{
	FMatchMesh Shape;
	const bool bNone = Shape.AddBox(FVector(0, 0, 50), FVector(-1, 100, 100));
	if (!Shape.AddBox(FVector(0, 0, 50), FVector(200, 100, 100))) return;
	UE_LOG(LogTemp, Display, TEXT("box %d %d, from %s to %s"), bNone, Shape.TriangleCount(), *Shape.GetBounds().Min.ToString(), *Shape.GetBounds().Max.ToString());
	for (int32 I = 0; I < Shape.TriangleCount(); ++I) // Each faces away from the middle
	{
		const FVector A = Shape.Vertices[Shape.Indices[I * 3]], B = Shape.Vertices[Shape.Indices[I * 3 + 1]], C = Shape.Vertices[Shape.Indices[I * 3 + 2]];
		if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), A - FVector(0, 0, 50)) <= 0) UE_LOG(LogTemp, Display, TEXT("%d faces in"), I);
		if (FVector::DotProduct(FVector::CrossProduct(B - A, C - A), Shape.Normals[Shape.Indices[I * 3]]) <= 0) UE_LOG(LogTemp, Display, TEXT("%d's normal is the other way"), I);
	}
	FMatchMesh Round;
	Round.AddSphere(FVector::ZeroVector, 50, 8, 4);
	Round.AddCylinder(FVector(0, 0, 200), 25, 100, 8);
	const FBox Tall = Round.GetBounds();
	UE_LOG(LogTemp, Display, TEXT("round %d, from %.0f to %.0f"), Round.TriangleCount(), Tall.Min.Z, Tall.Max.Z);
	Round.Transform(FVector(0, 0, 10), FRotator(0, 90, 0), FVector(2, 1, 1));
	Round.Transform(FVector::ZeroVector, FQuat::Identity);
	UE_LOG(LogTemp, Display, TEXT("turned %.0f %.0f %.0f"), Round.GetBounds().Max.X, Round.GetBounds().Max.Y, Round.GetBounds().Max.Z);
	Shape.Append(Round);
	Shape.RecalculateNormals();
	const bool bTangents = Shape.RecalculateTangents();
	Shape.FlipWinding();
	UE_LOG(LogTemp, Display, TEXT("all %d, tangents %d %d, whole %d"), Shape.TriangleCount(), bTangents, Shape.Tangents.Num(), Shape.IsValid());
	Pieces.Add(Shape);
	const int32 Welded = Pieces[0].Weld(0.1f);
	Pieces[0].AddBox(FVector::ZeroVector, FVector(1, 1, 1));
	UE_LOG(LogTemp, Display, TEXT("piece %d %d"), Welded > 0, Pieces[0].TriangleCount());
	FMatchMesh Own;
	Own.Vertices = { FVector(0, 0, 0), FVector(100, 0, 0), FVector(0, 100, 0) };
	Own.Indices = { 0, 1, 2 };
	Pieces.Add(FMatchMesh{ .Vertices = Own.Vertices, .Indices = Own.Indices });
	UE_LOG(LogTemp, Display, TEXT("own %d, %d pieces"), Own.IsValid(), Pieces.Num());
	Shape.Clear();
	UE_LOG(LogTemp, Display, TEXT("cleared %d %d"), Shape.TriangleCount(), Shape.GetBounds().IsValid ? 1 : 0);
}

void AIsland::Paths()
{
	TArray<FVector> Corners;
	if (Nav.FindPath(FVector(-700, -700, 0), FVector(700, 700, 50), Corners) == EPathStatus::Complete)
	{
		UE_LOG(LogTemp, Display, TEXT("path of %d, from %s to %s"), Corners.Num(), *Corners[0].ToString(), *Corners.Last().ToString());
	}
	const EPathStatus Status = Nav.FindPath(FVector(-700, 0, 0), FVector(-700, 700, 0), Path);
	UE_LOG(LogTemp, Display, TEXT("kept %d of %d"), Path.Num(), static_cast<int32>(Status));
	FVector There;
	if (Nav.Nearest(FVector(0, 0, 500), There) >= 0) UE_LOG(LogTemp, Display, TEXT("nearest %.0f %.0f %.0f of %d"), There.X, There.Y, There.Z, Nav.TriangleCount());
	const bool bBlocked = Nav.Raycast(FVector(-700, 0, 0), FVector(-2000, 0, 0), There);
	UE_LOG(LogTemp, Display, TEXT("blocked %d at %.0f %.0f"), bBlocked, There.X, There.Y);
	for (int32 I = 0; I < Nav.TriangleCount(); ++I) Nav.Areas.Add(1);
	Nav.Costs = { 1, 2 };
	const EPathStatus Masked = Nav.FindPath(FVector(-700, 0, 0), FVector(-700, 700, 0), Path, 1);
	UE_LOG(LogTemp, Display, TEXT("masked %d"), Masked == EPathStatus::Invalid);
}

void AIsland::Walk()
{
	if (Match::Tick() == 2) Paths();
	if (Match::Tick() == 100) Body->ClearMesh();
}

void ABoulder::Fall()
{
	if (Match::Tick() == 90)
	{
		UE_LOG(LogTemp, Display, TEXT("rests at %.0f"), GetActorLocation().Z);
		if (On->Nav.FindPath(GetActorLocation(), FVector(700, 700, 0), On->Path) == EPathStatus::Complete) Next = On->Path[1];
		On->Nav.Nearest(FVector(0, 100, 0), Next);
		const bool bAdded = On->Ground.AddBox(FVector(0, 0, 500), FVector(100, 100, 100));
		On->Ground.AddBox(FVector(0, 0, 900), FVector(100, 100, 100));
		UE_LOG(LogTemp, Display, TEXT("another's %d: %d, path %d, next %.0f"), bAdded, On->Ground.TriangleCount(), On->Path.Num(), Next.Y);
		On->Body->SetMesh(On->Ground.Vertices, On->Ground.Indices);
	}
	if (Match::Tick() == 125) UE_LOG(LogTemp, Display, TEXT("falls %d"), GetActorLocation().Z < 0);
}
