#include "Chaser.h"

#include "Components/CapsuleComponent.h"

AChaser::AChaser()
{
	PrimaryActorTick.bCanEverTick = true;
	UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(34, 88);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
}

void AChaser::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Path->GetMoveStatus() != EMoveStatus::Moving) return;
	Shown = Path->GetPathPoints();
	ShownNext = Path->GetImmediateMoveDestination();
}

void AChaser::Think()
{
	if (Prey)
	{
		const EMoveStatus Was = Path->GetMoveStatus();
		Path->MoveToActor(Prey, 150);
		if (Was != EMoveStatus::Moving && Path->GetMoveStatus() == EMoveStatus::Moving) Say(TEXT("goes after it"));
		return;
	}
	if (Match::Tick() == GoAt) Ask(Goal);
	if (Match::Tick() == ThenAt) Ask(Then);
	if (Match::Tick() == StopAt) Path->StopMovement();
	if (Match::Tick() == PauseAt) Path->PauseMove();
	if (Match::Tick() == ResumeAt)
	{
		Say(FString::Printf(TEXT("has stood still, %s,"), Path->GetMoveStatus() == EMoveStatus::Paused ? TEXT("paused") : TEXT("not paused")));
		Path->ResumeMove();
	}
}

void AChaser::Arrived(const FMoveCompleted& Move)
{
	Moves += 1;
	Came = Move.Result;
	CameAt = Match::Tick();
	CameTo = GetActorLocation();
	const TCHAR* How = Move.Result == EMoveResult::Success ? TEXT("arrives") : Move.Result == EMoveResult::Blocked ? TEXT("is blocked") : Move.Result == EMoveResult::Aborted ? TEXT("is stopped") : TEXT("can't go");
	Say(FString::Printf(TEXT("%s, %.0f a second%s,"), How, Movement->Velocity.Size2D(), Path->DidMoveReachGoal() ? TEXT(", there") : TEXT("")));
}

void AChaser::Told(EMoveRequestResult Is) const
{
	const TArray<FVector> Points = Path->GetPathPoints();
	FString All = Is == EMoveRequestResult::Failed ? TEXT("doesn't go") : Is == EMoveRequestResult::AlreadyAtGoal ? TEXT("is there already") : TEXT("goes");
	if (Path->HasPartialPath()) All += TEXT(" part of the way");
	for (const FVector& Point : Points) All += FString::Printf(TEXT(" (%.0f %.0f %.0f)"), Point.X, Point.Y, Point.Z);
	Say(All);
}

void ARaft::Build()
{
	FMatchMesh Floor;
	Floor.AddGrid(FVector(0, 0, 20), FVector2D(1000, 400), FIntPoint(4, 2));
	FMatchNavigation::SetGround(this, FMatchNavMesh::FromMesh(Floor));
}
