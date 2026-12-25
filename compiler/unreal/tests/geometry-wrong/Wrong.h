#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() FMatchMesh Ground;
	UPROPERTY() FMatchNavMesh Nav;
	UPROPERTY() FBox Bounds;
	UPROPERTY() int32 Hits = 0;

	SIMULATE() void Run()
	{
		Ground.AddBox(FVector(0, 0, 0));
		Ground.AddCube(FVector(0, 0, 0), FVector(1, 1, 1));
		Ground.Vertex.Add(FVector(0, 0, 0));
		Nav.FromMesh(Ground);
		Nav = FMatchNavMesh::FromMesh(Hits);
		FMatchNavMesh::FindPath(FVector(0, 0, 0), FVector(1, 1, 1), Ground.Vertices);
		Nav.FindPath(FVector(0, 0, 0), FVector(1, 1, 1), Hits);
		Nav.Nearest(FVector(0, 0, 0), FVector(1, 1, 1));
		const FMatchMesh Kept = Ground;
		Kept.Clear();
		Hits = Ground.GetTriangles().Num();
		Hits = Ground.GetBounds().Volume;
		Body->SetMesh(Hits);
		Body->SetMesh();
		Body->SetMeshes(Ground);
	}
};
