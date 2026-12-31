#include "Hiker.h"
#include "Components/CapsuleComponent.h"

AHiker::AHiker()
{
	UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(34, 88);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
}

void AHiker::Think()
{
	if (Match::Tick() == 2) Path->MoveToLocation(Goal);
}

void AHiker::Arrived(const FMoveCompleted& Move)
{
	const FVector At = GetActorLocation();
	UE_LOG(LogTemp, Log, TEXT("at (%.0f, %.0f, %.0f) in tick %d: %d"), At.X, At.Y, At.Z, Match::Tick(), Path->DidMoveReachGoal() ? 1 : 0);
}
