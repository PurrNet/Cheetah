#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Island.generated.h"

/** Ground made in code from the match's own numbers, stood on and walked over. */
UCLASS()
class AIsland : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AIsland();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() FMatchMesh Ground;
	UPROPERTY() FMatchNavMesh Nav;
	UPROPERTY() TArray<FVector> Path;
	UPROPERTY() TArray<FMatchMesh> Pieces;
	UPROPERTY() int32 Triangles = 0;
	UPROPERTY() FVector Middle;

	ON(EarlySpawned) void Build();
	SIMULATE() void Walk();

private:
	void Shapes();
	void Paths();
	static float Height(int32 X, int32 Y);
};

/** Falls onto the island, and changes another's mesh. */
UCLASS()
class ABoulder : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABoulder();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<AIsland> On;
	UPROPERTY() FVector Next;

	SIMULATE() void Fall();
};
