#include "Passer.h"

#include "Components/CapsuleComponent.h"

APasser::APasser()
{
	UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(34, 88);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	Movement->bUseRVOAvoidance = true;
	Movement->AvoidanceConsiderationRadius = 500;
}

APathPasser::APathPasser()
{
	Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
}

void APasser::Walk()
{
	if (Match::Tick() == OnAt) Movement->SetAvoidanceEnabled(true);
	if (Match::Tick() == OffAt) Movement->SetAvoidanceEnabled(false);
	const FVector At = GetActorLocation();
	const FVector Left = FVector(Goal.X - At.X, Goal.Y - At.Y, 0);
	Aside = FMath::Max(Aside, FMath::Abs(At.Y - Goal.Y));
	Fastest = FMath::Max(Fastest, Movement->Velocity.Size());
	if (Other) Nearest = FMath::Min(Nearest, FVector::Dist2D(At, Other->GetActorLocation()));
	if (Match::Tick() == 125 && !bThere && !TryGetComponent<UPurrPathFollowing>()) Say(bStands ? TEXT("stands") : TEXT("isn't there"));
	if (bStands || bThere || TryGetComponent<UPurrPathFollowing>()) return;
	bThere = Left.Size() < 30;
	if (!bThere) Movement->AddMovementInput(Left.GetSafeNormal());
}

void APasser::Say(const TCHAR* What) const
{
	UE_LOG(LogTemp, Display, TEXT("%d %s, tick %d: %.0f from the other at the nearest, %.0f aside, %.0f a second at most"), Lane, What, Match::Tick(), Nearest, Aside, Fastest);
}

AGrouped::AGrouped()
{
	RootComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
}

void AGrouped::Begin()
{
	Movement->AvoidanceWeight = 0.8f;
	Movement->AvoidanceGroup.bGroup1 = true;
	Movement->AvoidanceGroup.ClearGroup(0);
	Movement->GroupsToAvoid.bGroup31 = bHides;
	Movement->GroupsToAvoid.bGroup2 = !bHides;
	Movement->GroupsToIgnore.SetGroup(2);
	Movement->GroupsToIgnore.bGroup3 |= bHides;
	Kept = Movement->GroupsToIgnore;
	Kept.Packed |= 1;
	Movement->SetGroupsToIgnoreMask(Kept);
	Kept = Of(5);
	Movement->SetGroupsToAvoidMask(Movement->GetGroupsToAvoidMask() & ~16);
	FNavAvoidanceMask None;
	None.SetFlagsDirectly(6);
	Movement->SetAvoidanceGroupMask(None);
	Movement->SetGroupsToIgnoreMask(FNavAvoidanceMask{ .bGroup31 = true });
	Kept = FNavAvoidanceMask{ .bGroup2 = bHides, .bGroup31 = true };
	UE_LOG(LogTemp, Display, TEXT("90 is in %d, goes around %d and not %d, and kept %d: %s, %s"), Movement->AvoidanceGroup.Packed, Movement->GetGroupsToAvoidMask(), Movement->GroupsToIgnore.Packed, Kept.Packed,
		Movement->GroupsToIgnore.bGroup3 ? TEXT("3") : TEXT("not 3"), Movement->GroupsToIgnore.HasGroup(4) ? TEXT("4") : TEXT("not 4"));
}

FNavAvoidanceMask AGrouped::Of(int32 Group) const
{
	FNavAvoidanceMask Its = FNavAvoidanceMask();
	Its.SetGroup(Group);
	return Its;
}
