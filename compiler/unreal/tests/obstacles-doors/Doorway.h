#pragma once

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "CoreMinimal.h"
#include "NavModifierComponent.h"
#include "PurrBody.h"
#include "PurrPathFollowing.h"
#include "Doorway.generated.h"

/** A door in the only way between two places. It slides up as it opens, and is a little lower there. */
UCLASS()
class ADoorway : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ADoorway();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Leaf;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TArray<int32> Turns; // The ticks in which it opens, or shuts
	UPROPERTY() bool bOpen = false;

	SIMULATE() void Turn()
	{
		if (!Turns.Contains(Match::Tick())) return;
		bOpen = !bOpen;
		Leaf->SetRelativeLocation(FVector(0, 0, bOpen ? 400 : 100));
		Leaf->SetBoxExtent(FVector(20, 120, bOpen ? 90 : 100));
	}
};

/** Something heavy in the way: its Nav Modifier has nobody walk where it stands. */
UCLASS()
class APallet : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APallet();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Load;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UNavModifierComponent> Modifier;
};

/** Goes to its goal as soon as there's a way. */
UCLASS()
class AVisitor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AVisitor();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() FVector Goal = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<APallet> Load; // What's in its way...
	UPROPERTY() float Nearest = 100000; // ...and how near it came to its middle
	UPROPERTY() int32 Went = 0; // How often it set off
	UPROPERTY() int32 CameAt = 0;
	UPROPERTY() float Farthest = -100000; // How far along x it ever got

	SIMULATE() void Think();
	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move);
	void Say(const FString& What) const;
};

/** What it cuts by, a level's Details say. */
UCLASS()
class ALump : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Post; // One of the level's that it's beside
	UPROPERTY() FVector Beside = FVector::ZeroVector;

	SIMULATE() void Look()
	{
		if (Post) Beside = Post->GetActorLocation();
	}
};

/** Feels for ground at points 10 cm apart, a row of them in each tick. */
UCLASS()
class ADowser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Across = 0;
	UPROPERTY() int32 Down = 0;
	UPROPERTY() TArray<int32> Found; // 0 for none, 1 for dear ground and 2 for the rest

	SIMULATE() void Feel();
};
