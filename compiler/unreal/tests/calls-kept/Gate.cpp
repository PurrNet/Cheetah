#include "Gate.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

// A return may give what gives nothing
void AGate::Tick()
{
	if (Age > 3) return Fire(Bump(2));
	FireAgain(1);
}

// How much room is asked for is nothing to the match, but what works it out is done
void AGate::Empty()
{
	auto Many = [&]() { return Bump(1); };
	Items.Reserve(Many());
	Items.Reset(Bump(2));
	Scores.Reserve(Bump(3) + Many());
}

void AGate::Lists()
{
	Age = Items.IsValidIndex(Bump(1)) ? 1 : 0;
	Items[Bump(1) % 3] = Bump(2);
	Pick(3)->Items.Add(Bump(4));
	Pick(5)->Age += Bump(6);
	Scores.FindOrAdd(Bump(7)) += Bump(8);
}

void AGate::Asks()
{
	if ((Age > 2 && Bump(1) > 0) || (Other && Other->Bump(2) > 1)) Age = 0;
	const int32 Got = Bump(3) > 2 ? Bump(4) : Bump(5);
	switch (Bump(6))
	{
	case 1: Fire(Got); break;
	case 1 + 1: Fire(Bump(7)); break;
	default: break;
	}
	for (int32 I = Bump(1); I < Bump(9); I += Bump(2)) Fire(I);
}

// What a member of Unreal's is asked of, and what it's given, whose Purr has them more than once
void AGate::Members()
{
	Pick(1)->SetActorTransform(FTransform(Place(2)));
	Pick(1)->SetActorLocation(Place(2), false, nullptr, ETeleportType::TeleportPhysics);
	Pick(1)->Body->SetPhysicsLinearVelocity(Place(2), Bump(3) > 2);
	Pick(1)->Fire(Items.Remove(Bump(2)));
	Pick(1)->AttachToActor(Pick(2), FAttachmentTransformRules::KeepWorldTransform);
	const FVector Far = Place(1).MirrorByVector(Place(2)).BoundToCube(Bump(3));
	const AGate* Seen = Cast<AGate>(GetOwnerOf(Bump(1)));
	if (Seen && FMath::PointDistToSegment(Place(1), Place(2), Place(3)) > Far.X) Age++;
	TArray<AGate*> There;
	Match::SphereOverlapActors(There, Place(1), 50, Pick(2)); // (whoever is there)
}

// What nothing takes the value of, and what's given that is nothing to the match
void AGate::Leaves()
{
	FMath::Max(Bump(1), Bump(2));
	Place(3).GetSafeNormal();
	Pick(4)->GetAttachParentActor();
	Box->SetBoxExtent(Place(5), Bump(6) > 0);
	if (Match::Spawn<AGate>(Place(7)) != nullptr) Age++;
	Match::RandRange(1, 6);
	GetActorLocation();
	Items.ContainsByPredicate([&](int32 One) { return Bump(One) > 2; });
	Scores.FindAndRemoveChecked(Bump(8));
}

// What a call changes is read before it, and what takes something out does something. A case is as much of a number as its type holds
void AGate::Before()
{
	const FVector Was = GetActorLocation().BoundToCube(Rise(3));
	const FVector Rests = Pick(1)->GetRootComponent()->GetRelativeTransform().GetLocation() + Was;
	Age = Scores.Num() - Scores.FindAndRemoveChecked(Bump(2));
	auto Twice = [&]() { return Age > 2 && Bump(3) > 1 ? Rests.X : 0; };
	if (Twice() + Twice() > 1) Age = 0;
	switch (Age)
	{
	case 257: Fire(1); break;
	case static_cast<uint8>(257): Fire(2); break;
	default: break;
	}
}

// Which World is all the same to the match, which has one, but what finds it is done
void AGate::Worlds()
{
	for (TActorIterator<AGate> It(Pick(1)->GetWorld()); It; ++It) It->Fire(2);
	for (AGate* One : TActorRange<AGate>(Other->GetWorld())) One->Fire(3);
	Text = UGameplayStatics::GetCurrentLevelName(Pick(4));
}

double AGate::Rise(double By)
{
	SetActorLocation(GetActorLocation() + FVector(0, 0, By));
	return By;
}

ASimulatedActor* AGate::GetOwnerOf(int32 By)
{
	return Pick(By);
}

FVector AGate::Place(int32 By)
{
	return FVector(Bump(By));
}

int32 AGate::Bump(int32 By)
{
	Shots = Shots * 10 + By;
	return By;
}

void AGate::Fire(int32 By)
{
	Shots += By;
}

void AGate::FireAgain(int32 By)
{
	return Fire(By + 1);
}

AGate* AGate::Pick(int32 By)
{
	Bump(By);
	return this;
}
