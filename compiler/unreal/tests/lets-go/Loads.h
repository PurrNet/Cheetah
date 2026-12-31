#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Loads.generated.h"

UCLASS()
class ACart : public ASimulatedActor
{
	GENERATED_BODY()
};

// One that puts itself somewhere, and has a body of its own
UCLASS()
class AHopper : public ACart
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;

	SIMULATE() void Hop()
	{
		if (Match::Tick() != 10) return;
		TeleportTo(GetActorLocation() + FVector(10, 0, 0), FRotator(0, 6, 0));
		Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
	}
};

UCLASS()
class ALoad : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
};

// What becomes of a body that doesn't simulate and is let go of one or two ticks after it was turned, moved or put
// somewhere, by itself or by what it's attached to. It goes on at the speed of the step before, which took it there or
// left it still, and what's put somewhere has no speed
UCLASS()
class AYard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<TObjectPtr<ACart>> Carts;
	UPROPERTY() TArray<TObjectPtr<ALoad>> Loads;
	UPROPERTY() TArray<TObjectPtr<ACart>> Trucks; // What some are put on, and others are on and taken off

	// Of a lane: by what it's moved, how soon it's let go of, and how it's moved
	static bool IsCarried(int32 Lane) { return Lane < 20 ? Lane % 2 == 1 : Lane < 22 || Lane > 23; }
	static int32 After(int32 Lane) { return 1 + (Lane >= 20 ? Lane % 2 : Lane / 2 % 2); }
	static int32 How(int32 Lane) { return Lane < 22 ? Lane / 4 : Lane < 26 ? 6 : Lane < 28 ? 2 : 4; }
	static bool IsFlipped(int32 Lane) { return Lane >= 26; } // The cart it's on, whose scale is below zero along X

	SIMULATE() void Work()
	{
		const int32 Now = Match::Tick();
		for (int32 Lane = 0; Lane < Loads.Num(); Lane++)
		{
			ALoad* Load = Loads[Lane];
			ACart* Cart = Carts[Lane];
			if (Now == 2 && IsCarried(Lane)) Load->AttachToActor(Cart, FAttachmentTransformRules::KeepWorldTransform);
			if (Now == 2 && How(Lane) == 6)
			{
				if (IsCarried(Lane)) Cart->AttachToActor(Trucks[Lane], FAttachmentTransformRules::KeepWorldTransform);
				else Load->AttachToActor(Trucks[Lane], FAttachmentTransformRules::KeepWorldTransform);
			}
			if (Now == 10)
			{
				if (IsCarried(Lane)) Moves(Cart, How(Lane), Trucks[Lane]);
				else Moves(Load, How(Lane), Trucks[Lane]);
			}
			if (Now == 10 + After(Lane)) Load->Body->SetSimulatePhysics(true);
		}
	}

	static void Moves(ASimulatedActor* What, int32 Way, ACart* Truck)
	{
		const FVector At = What->GetActorLocation() + FVector(10, 0, 0);
		if (Way == 0) What->SetActorRotation(FRotator(0, 6, 0));
		if (Way == 1) What->SetActorLocation(At);
		if (Way == 2) What->TeleportTo(At, FRotator(0, 6, 0));
		if (Way == 3) What->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
		if (Way == 4) What->AttachToActor(Truck, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		if (Way == 6) What->DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform); // Its place on the truck, in the level
	}

	SIMULATE(After = Stages::Physics) void Say()
	{
		if (Match::Tick() != 13) return;
		for (int32 Lane = 0; Lane < Loads.Num(); Lane++)
		{
			const FVector At = Loads[Lane]->GetActorLocation(), Goes = Loads[Lane]->Body->GetPhysicsLinearVelocity();
			UE_LOG(LogTemp, Display, TEXT("%s, let go of %d after, %s: at %.1f %.1f, facing %.1f, going %.0f %.0f, turning %.2f"),
				How(Lane) == 0 ? TEXT("turned") : How(Lane) == 1 ? TEXT("moved") : How(Lane) == 2 ? TEXT("put and turned") : How(Lane) == 3 ? TEXT("put") : How(Lane) == 4 ? TEXT("put on a truck") : How(Lane) == 5 ? TEXT("put by a hopper") : TEXT("taken off a truck"), After(Lane), IsFlipped(Lane) ? TEXT("carried by a flipped one") : IsCarried(Lane) ? TEXT("carried") : TEXT("by itself"),
				At.X, At.Y - Lane * 1000, Loads[Lane]->GetActorRotation().Yaw, Goes.X, Goes.Y, Loads[Lane]->Body->GetPhysicsAngularVelocityInRadians().Z);
		}
	}
};
