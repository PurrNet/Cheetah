#include "Climber.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"

AClimber::AClimber()
{
	UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(34, 88);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
}

void AClimber::Say(const FString& What) const
{
	const FVector At = GetActorLocation();
	UE_LOG(LogTemp, Log, TEXT("%d in tick %d at (%.0f, %.0f, %.0f): %s"), Lane, Match::Tick(), At.X, At.Y, At.Z, *What);
}

void AClimber::Think()
{
	if (Match::Tick() == 2)
	{
		if (Boat) Path->MoveToActor(Boat, 100);
		else Path->MoveToLocation(Goal);
		Say(FString::Printf(TEXT("%d points, partial %d"), Path->GetPathPoints().Num(), Path->HasPartialPath() ? 1 : 0));
	}
	if (Path->IsCurrentSegmentNavigationLink()) Over++;
	Highest = FMath::Max(Highest, float(GetActorLocation().Z));
}

void AClimber::Climb()
{
	if (!bClimbs || Top.IsZero() || !Path->IsCurrentSegmentNavigationLink()) return;
	const FVector To = Top - GetActorLocation();
	Movement->Launch(To.Z > 0 ? FVector(0, 0, 300) : FVector(To.X, To.Y, 0).GetSafeNormal() * 300 + FVector(0, 0, 10), true, true);
}

void AClimber::Landed(const FLanded& Fall)
{
	if (bLeaps) Say(TEXT("lands"));
}

void AClimber::Jump(const FSmartLinkReached& Link)
{
	Say(FString::Printf(TEXT("came to %s, for (%.0f, %.0f, %.0f)"), Link.Link ? TEXT("a proxy") : TEXT("a component"), Link.Destination.X, Link.Destination.Y, Link.Destination.Z));
	Top = Link.Destination;
	if (!bLeaps) return;
	FVector Speed;
	if (UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, GetActorLocation(), Link.Destination)) Movement->Launch(Speed, true, true);
}

void AClimber::Arrived(const FMoveCompleted& Move)
{
	Say(FString::Printf(TEXT("%s, %d ticks on a link, highest %.0f"), Move.Result == EMoveResult::Success && Path->DidMoveReachGoal() ? TEXT("there") : TEXT("as near as it comes"), Over, Highest));
}

void AGatekeeper::Watch()
{
	if (Match::Tick() == ShutsAt) Gate->SetSmartLinkEnabled(false);
	if (Match::Tick() == OpensAt) Gate->SetSmartLinkEnabled(true);
	const bool bNow = Gate->HasMovingAgents();
	if (bNow != bBusy) UE_LOG(LogTemp, Log, TEXT("the gate in tick %d is %s, and %s"), Match::Tick(), bNow ? TEXT("busy") : TEXT("free"), Gate->IsSmartLinkEnabled() ? TEXT("open") : TEXT("shut"));
	bBusy = bNow;
}

void APlank::Lie()
{
	if (Match::Tick() == LaidAt) FMatchNavigation::SetLinks(this, { FNavigationLink(FVector(-250, 0, 0), FVector(250, 0, 0)) });
	if (Match::Tick() == GoneAt) FMatchNavigation::SetLinks(this, {});
}

ABarge::ABarge()
{
	UBoxComponent* Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetBoxExtent(FVector(300, 200, 20));
	Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Hull;
	CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"))->Type = EPurrBodyType::Kinematic;
}

void ABarge::Build()
{
	FMatchMesh Deck;
	Deck.AddGrid(FVector(0, 0, 20), FVector2D(600, 400), FIntPoint(2, 2));
	FMatchNavigation::SetGround(this, FMatchNavMesh::FromMesh(Deck));
	FNavigationLink Gangway(FVector(-250, 0, 20), FVector(-400, 0, 0));
	Gangway.MaxFallDownLength = 0;
	FMatchNavigation::SetLinks(this, { Gangway });
}
