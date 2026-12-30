#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Yard.generated.h"

UCLASS()
class ATruck : public ASimulatedActor
{
	GENERATED_BODY()
};

UCLASS()
class ABale : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;

	void Load(ASimulatedActor* On)
	{
		Body->SetSimulatePhysics(false);
		AttachToActor(On, FAttachmentTransformRules::KeepWorldTransform);
	}

	void Throw(const FVector& Way)
	{
		Body->SetSimulatePhysics(true);
		Body->SetPhysicsLinearVelocity(Way);
	}

	void Drop(ASimulatedActor* On)
	{
		AttachToActor(On, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}

	// Another method, which goes by no line of the one above
	bool IsHigh() const
	{
		return Height() > 100;
	}

	virtual float Height() const
	{
		return GetActorLocation().Z;
	}

	float Top() const
	{
		return GetActorLocation().Z + 10;
	}

	// Asked in the tick that moves it, which has it where it now is
	void Hop(float Up)
	{
		AddActorWorldOffset(FVector(0, 0, Up));
		UE_LOG(LogTemp, Display, TEXT("hops to %.0f, its top to %.0f"), Height(), Top());
	}
};

UCLASS()
class ATallBale : public ABale
{
	GENERATED_BODY()
public:
	virtual float Height() const override
	{
		return Super::Height() + GetActorScale3D().Z * 100;
	}
};

// What's on an Actor goes with it, and what comes off stays where it is
UCLASS()
class AYard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ATruck> Truck;
	UPROPERTY() TObjectPtr<ABale> Bale;
	UPROPERTY() TObjectPtr<ABale> Loose;
	UPROPERTY() TObjectPtr<ABale> Made;
	UPROPERTY() int32 Step = 0;

	void Say(const ABale* What) const
	{
		const FVector At = What->GetActorLocation(), Own = What->GetRootComponent()->GetRelativeLocation();
		const FVector Size = What->GetActorScale3D();
		UE_LOG(LogTemp, Display, TEXT("%d: at %.1f %.1f %.1f facing %.0f, %.1f %.1f %.1f on it, %.2f large"), Step, At.X, At.Y, At.Z, What->GetActorRotation().Yaw, Own.X, Own.Y, Own.Z, Size.X);
	}

	// Where its body is, which the match's traces meet
	void Feel(const ABale* What) const
	{
		const FVector At = What->GetActorLocation();
		FHitResult Hit;
		const bool bThere = Match::LineTrace(Hit, At + FVector(0, 0, 500), At - FVector(0, 0, 500), this);
		UE_LOG(LogTemp, Display, TEXT("%d: its body is there: %s"), Step, !bThere ? TEXT("nothing is") : Hit.GetActor() == What ? TEXT("yes") : TEXT("no"));
	}

	SIMULATE() void Work()
	{
		Step++;
		if (Step == 1) Bale->Load(Truck);
		if (Step == 2)
		{
			Say(Bale);
			TArray<ABale*> On;
			Truck->GetAttachedActors(On);
			UE_LOG(LogTemp, Display, TEXT("%d on the truck, the crate %s, and the truck on it %s"), On.Num(), Bale->IsAttachedTo(Truck) ? TEXT("yes") : TEXT("no"), Truck->IsAttachedTo(Bale) ? TEXT("yes") : TEXT("no"));
			if (const ATruck* Its = Cast<ATruck>(Bale->GetAttachParentActor())) UE_LOG(LogTemp, Display, TEXT("which is at %.0f"), Its->GetActorLocation().X);
			Truck->SetActorLocation(FVector(1000, 0, 0));
			Say(Bale);
		}
		if (Step == 3) Feel(Bale);
		if (Step == 3) Truck->SetActorRotation(FRotator(0, 180, 0));
		if (Step == 4) Say(Bale);
		if (Step == 4) Feel(Bale);
		if (Step == 5) Bale->SetActorRelativeLocation(FVector(0, 0, 30));
		if (Step == 5) Bale->SetActorRelativeRotation(FRotator(0, 45, 0));
		if (Step == 6) Say(Bale);
		if (Step == 6) Bale->SetActorLocationAndRotation(FVector(1100, 0, 0), FRotator(0, 10, 0));
		if (Step == 7) Say(Bale);
		if (Step == 7) Bale->SetActorScale3D(FVector(3));
		if (Step == 8) Say(Bale);
		if (Step == 8) Bale->DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
		if (Step == 9) Say(Bale);
		if (Step == 9) Feel(Bale);
		if (Step == 9) Bale->AttachToActor(Truck, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		if (Step == 10) Say(Bale);
		if (Step == 10) Feel(Bale);
		if (Step == 10) Bale->AttachToActor(Truck, FAttachmentTransformRules(EAttachmentRule::KeepWorld, EAttachmentRule::SnapToTarget, EAttachmentRule::KeepRelative, false));
		if (Step == 11) Say(Bale);
		if (Step == 11) Feel(Bale);
		if (Step == 11) Bale->DetachFromActor(FDetachmentTransformRules(EDetachmentRule::KeepWorld, EDetachmentRule::KeepRelative, EDetachmentRule::KeepWorld, false));
		if (Step == 12) Say(Bale);
		if (Step == 12) Feel(Bale);
		if (Step == 12) Say(Loose); // In the crate's way from where it was to the truck, which it jumped
		if (Step == 12) Bale->Load(Truck);
		if (Step == 13) Bale->Throw(FVector(600, 0, 0));
		if (Step == 14) Say(Bale);
		if (Step == 16) Say(Bale);
		if (Step == 16) UE_LOG(LogTemp, Display, TEXT("off the truck: %s"), Bale->GetAttachParentActor() ? TEXT("no") : TEXT("yes"));
		if (Step == 16) Loose->AttachToActor(Truck, FAttachmentTransformRules::KeepWorldTransform); // It simulates
		if (Step == 18) UE_LOG(LogTemp, Display, TEXT("what simulates is carried: %s"), Loose->GetAttachParentActor() ? TEXT("yes") : TEXT("no"));
		if (Step == 18) Loose->TeleportTo(FVector(0, 500, 500), FRotator(0, 90, 0));
		if (Step == 18) Say(Loose);
		if (Step == 19) Loose->TeleportTo(FVector(500, 0, 0), FRotator::ZeroRotator);
		if (Step == 19) Spawned();
		if (Step == 20) Say(Made);
		if (Step == 21) Feel(Made);
		if (Step == 21) Say(Loose); // Not pushed by one that's spawned on the truck
		if (Step == 20) Truck->SetActorLocation(FVector(2000, 0, 0));
		if (Step == 21) Truck->Destroy();
		if (Step == 22) UE_LOG(LogTemp, Display, TEXT("the truck is gone: %s"), IsValid(Truck) ? TEXT("no") : TEXT("yes"));
		if (Step == 22 && IsValid(Made)) Say(Made);
		if (Step == 22) Made->AttachToActor(Truck, FAttachmentTransformRules::SnapToTargetIncludingScale); // It's gone: nothing
		if (Step == 23) Say(Made);
		if (Step == 27) Bale->Drop(Loose);
		if (Step == 28) UE_LOG(LogTemp, Display, TEXT("dropped on the loose one: %s, high up: %s"), Bale->IsAttachedTo(Loose) ? TEXT("yes") : TEXT("no"), Bale->IsHigh() ? TEXT("yes") : TEXT("no"));
		if (Step == 28) Say(Bale);
		if (Step == 28) Say(Loose);
		if (Step == 28) Bale->Hop(20);
		if (Step == 29) UE_LOG(LogTemp, Display, TEXT("its top is at %.0f"), Bale->Top());
		if (Step == 29) Bale->Tags.Add(TEXT("Dropped"));
		if (Step == 30) UE_LOG(LogTemp, Display, TEXT("tagged: %s"), Bale->ActorHasTag(TEXT("Dropped")) ? TEXT("yes") : TEXT("no"));
		if (Step == 23) SetActorTransform(FTransform(FRotator(0, 30, 0), FVector(1, 2, 3), FVector(2)));
		if (Step == 24)
		{
			Loose->SetActorEnableCollision(false);
			SetActorEnableCollision(!GetActorEnableCollision()); // It has no body
		}
		if (Step == 25) Feel(Loose);
		if (Step == 25) Loose->SetActorEnableCollision(!Loose->GetActorEnableCollision());
		if (Step == 26) Feel(Loose);
		if (Step == 24) UE_LOG(LogTemp, Display, TEXT("the yard: %.0f %.0f, %.0f, %.0f"), GetActorLocation().X, GetActorLocation().Y, GetActorRotation().Yaw, GetActorScale3D().X);
	}

	void Spawned()
	{
		ABale* One = Match::Spawn<ABale>(FVector(5, 0, 0), FRotator(0, 77, 0));
		One->AttachToActor(Truck, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Made = One;
	}
};
