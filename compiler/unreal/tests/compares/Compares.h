#pragma once

#include "SimulatedActor.h"
#include "Compares.generated.h"

USTRUCT()
struct FMark
{
	GENERATED_BODY()

	UPROPERTY() int32 At = 0;
	UPROPERTY() FString Said;
	bool operator==(const FMark& Other) const { return At == Other.At; }
};

/** Compared by its fields: a text whatever its case, and a FMark by its own ==. */
USTRUCT()
struct FTrail
{
	GENERATED_BODY()

	UPROPERTY() FString Name;
	UPROPERTY() TArray<FMark> Marks;
	UPROPERTY() FMark Last;
	UPROPERTY() FVector Way = FVector::ZeroVector;

	bool operator==(const FTrail& Other) const = default;
};

UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Far = 0;
	UPROPERTY() TArray<FTrail> Trails;

	SIMULATE()
	void Walk()
	{
		if (Match::Tick() != 1) return;
		// What a pointer to const points at stays as it is, and which one it is may change
		const AWalker* Best = nullptr;
		for (const AWalker* One : Match::FindAll<AWalker>())
		{
			if (!Best || One->Far > Best->Far) Best = One;
		}
		AWalker* const Me = this;
		FTrail Trail;
		Trail.Name = TEXT("North");
		Trail.Marks = { FMark{1, TEXT("a")}, FMark{2, TEXT("b")} };
		FTrail Other = Trail;
		Other.Name = TEXT("north");
		Other.Marks[1].Said = TEXT("c");
		const bool bSame = Trail == Other;
		Other.Marks[1].At = 3;
		Me->Trails = { Other, Trail };
		UE_LOG(LogTemp, Display, TEXT("%d: best %d, same %d, then %d, found at %d of %d"), Far, Best->Far, bSame, Trail != Other, Trails.Find(Trail), Trails.Num());
	}
};
