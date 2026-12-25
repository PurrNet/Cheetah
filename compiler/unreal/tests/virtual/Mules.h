#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Mules.generated.h"

// An Actor calls its own virtual methods, whose overrides have it as the calling one has left it so far
UCLASS()
class AMule : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Load = 0;
	UPROPERTY() int32 Trips = 0;
	virtual void Take(int32 More) { Load += More; }
	virtual int32 Drop(int32 Less) { Load -= Less; return Load; }
	virtual int32 Weighs() const { return Load; }
	virtual float Reaches() const { return GetActorLocation().X; }
	virtual void Step() { AddActorWorldOffset(FVector(1, 0, 0)); }

	SIMULATE() void Go()
	{
		if (Trips++ > 0) return;
		Load = 5;
		Take(1);
		const int32 Took = Load;
		SetActorLocation(FVector(100, 0, 0));
		const float From = Reaches();
		Step();
		Load += 2;
		const int32 Had = Weighs(), Left = Drop(3) + 1000;
		UE_LOG(LogTemp, Display, TEXT("takes %d, weighs %d, keeps %d (%d), from %.0f to %.0f"), Took, Had, Left, Load, From, GetActorLocation().X);
	}
};

UCLASS()
class AOldMule : public AMule
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Rests = 0;
	virtual void Take(int32 More) override { Load += More * 2; Rests++; }
	virtual int32 Drop(int32 Less) override { Load -= Less * 2; Rests += 10; return Load; }
	virtual int32 Weighs() const override { return Load * 100 + Rests; }
	virtual float Reaches() const override { return Super::Reaches() + 0.4f + Rests; }
	virtual void Step() override { AddActorWorldOffset(FVector(0.6f, 0, 0)); }
};

// Asks others where they are, with nothing attached in the match
UCLASS()
class AStable : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE(After = AMule::Go) void Asks()
	{
		if (Match::Tick() != 5) return;
		for (const AMule* One : Match::FindAll<AMule>()) UE_LOG(LogTemp, Display, TEXT("one reaches %.0f"), One->Reaches());
	}
};
