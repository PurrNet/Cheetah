#pragma once

#include "CoreMinimal.h"
#include "PurrPathFollowing.h"
#include "Chaser.generated.h"

// Goes where it's told by the plugin's Purr Path Following (--library), which walks its Purr Character Movement
UCLASS()
class AChaser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AChaser();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() FVector Goal = FVector::ZeroVector;
	UPROPERTY() int32 GoAt = 10; // Below 0 is as it spawns
	UPROPERTY() bool bStraight = false;
	UPROPERTY() float Radius = -1;
	UPROPERTY() FVector Then = FVector::ZeroVector; // Where it's sent on the way
	UPROPERTY() int32 ThenAt = -1;
	UPROPERTY() int32 StopAt = -1;
	UPROPERTY() int32 PauseAt = -1;
	UPROPERTY() int32 ResumeAt = -1;
	UPROPERTY() TObjectPtr<ASimulatedActor> Prey; // It goes after this one, and asks each tick
	UPROPERTY() int32 Moves = 0; // That ended: the last one's how, when and where
	UPROPERTY() EMoveResult Came = EMoveResult::Invalid;
	UPROPERTY() int32 CameAt = 0;
	UPROPERTY() FVector CameTo = FVector::ZeroVector;

	ON(Spawned) void Begin()
	{
		if (GoAt < 0) Ask(Goal);
	}

	SIMULATE() void Think();

	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move);

	void Ask(FVector To)
	{
		const EMoveRequestResult Is = Path->MoveToLocation(To, Radius, true, !bStraight);
		Told(Is);
	}
	void Told(EMoveRequestResult Is) const;

	virtual void Tick(float DeltaSeconds) override;
	TArray<FVector> Shown; // This machine's: the way it went as this last looked
	FVector ShownNext = FVector::ZeroVector;
	void Say(const FString& What) const
	{
		const FVector At = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("%d %s at %.0f %.0f %.0f, tick %d"), Lane, *What, At.X, At.Y, At.Z, Match::Tick());
	}
};

// What one goes after: up and down in y
UCLASS()
class APrey : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Flee()
	{
		if (Match::Tick() < 380) AddActorWorldOffset(FVector(0, Match::Tick() / 130 % 2 == 0 ? 300 : -300, 0) * Match::DeltaTime());
	}
};

// Sends another
UCLASS()
class ABoss : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AChaser> Minion;
	UPROPERTY() FVector Goal = FVector::ZeroVector;

	SIMULATE() void Order()
	{
		if (Match::Tick() == 10) Minion->Path->MoveToLocation(Goal);
		if (Match::Tick() == 20 && Minion->Path->GetMoveStatus() == EMoveStatus::Moving) UE_LOG(LogTemp, Display, TEXT("%d goes, as its boss sees"), Minion->Lane);
	}
};

// Makes one, and sends it in the same tick
UCLASS()
class ANest : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TSubclassOf<AChaser> Kind;

	SIMULATE() void Hatch()
	{
		if (Match::Tick() != 150) return;
		AChaser* Made = Match::Spawn<AChaser>(Kind, FVector(100, 900, 91));
		Made->Lane = 17;
		Made->GoAt = 1000;
		Made->Path->AcceptanceRadius = 20;
		Made->Ask(FVector(400, 900, 0));
	}
};

// Makes one by its class, which no UPROPERTY of its names
UCLASS()
class ABurrow : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Dig()
	{
		if (Match::Tick() == 150) Match::Spawn<AChaser>(GetActorLocation());
	}
};

// Has ground its own code makes, and goes along y with who is on it
UCLASS()
class ARaft : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Build();
	SIMULATE() void Drift()
	{
		if (Match::Tick() >= 20) AddActorWorldOffset(FVector(0, -100, 0) * Match::DeltaTime());
	}
};
