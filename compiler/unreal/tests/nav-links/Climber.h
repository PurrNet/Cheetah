#pragma once

#include "CoreMinimal.h"
#include "Navigation/NavLinkProxy.h"
#include "PurrBody.h"
#include "PurrPathFollowing.h"
#include "Climber.generated.h"

/** Goes from one floor to another, over what links them. */
UCLASS()
class AClimber : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AClimber();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() FVector Goal = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<ASimulatedActor> Boat; // ...or this
	UPROPERTY() bool bLeaps = false; // It throws itself over a smart link
	UPROPERTY() bool bClimbs = false; // It goes up one, hand over hand
	UPROPERTY() FVector Top = FVector::ZeroVector;
	UPROPERTY() float Highest = 0;
	UPROPERTY() int32 Over = 0; // How many ticks it was on a link

	SIMULATE() void Think();
	SIMULATE(Before = UPurrPathFollowing::Follow) void Climb();
	ON(SmartLinkReached) void Jump(const FSmartLinkReached& Link);
	ON(Landed) void Landed(const FLanded& Fall);
	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move);
	void Say(const FString& What) const;
};

/** Shuts a smart link while someone's on their way to it, and opens it again. */
UCLASS()
class AGatekeeper : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ANavLinkProxy> Gate;
	UPROPERTY() int32 ShutsAt = 0;
	UPROPERTY() int32 OpensAt = 0;
	UPROPERTY() bool bBusy = false;

	SIMULATE() void Watch();
};

/** A plank that somebody lays over a gap. */
UCLASS()
class APlank : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 LaidAt = 0;
	UPROPERTY() int32 GoneAt = 0;

	SIMULATE() void Lie();
};

/** Comes to a shore, with ground of its own and a gangway that reaches down to where people wait. */
UCLASS()
class ABarge : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABarge();
	ON(Spawned) void Build();
	SIMULATE() void Sail()
	{
		if (GetActorLocation().X > 1150) AddActorWorldOffset(FVector(-100, 0, 0) * Match::DeltaTime());
	}
};
