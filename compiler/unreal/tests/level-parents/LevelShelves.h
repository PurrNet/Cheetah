#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "LevelShelves.generated.h"

UCLASS()
class AShelfCart : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 GoesAt = 0;
	UPROPERTY(EditAnywhere) float Lasts = 0;

	SIMULATE() void Go()
	{
		if (Lasts > 0 && Match::Tick() == 1) SetLifeSpan(Lasts);
		if (GoesAt && Match::Tick() == GoesAt) Destroy();
	}
};

// On a shelf of the level that isn't in the match
UCLASS()
class AShelfBook : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FString Called;
	UPROPERTY(EditAnywhere) TObjectPtr<AShelfCart> Cart;
	UPROPERTY(EditAnywhere) TObjectPtr<AShelfBook> Next;
	UPROPERTY() FVector There = FVector(0, 0, 0);
	UPROPERTY() FRotator Faces = FRotator(0, 0, 0);

	void Say(const FString& When) const
	{
		const FVector At = GetActorLocation(), On = GetRootComponent()->GetRelativeLocation(), Size = GetActorScale3D(), OnSize = GetRootComponent()->GetRelativeScale3D();
		const FRotator Turn = GetActorRotation(), OnTurn = GetRootComponent()->GetRelativeRotation();
		UE_LOG(LogTemp, Display, TEXT("%s %s: (%.1f, %.1f, %.1f) yaw %.1f x%.1f, there (%.1f, %.1f, %.1f) yaw %.1f x%.1f, %s"), *Called, *When, At.X, At.Y, At.Z, Turn.Yaw, Size.X,
			On.X, On.Y, On.Z, OnTurn.Yaw, OnSize.X, GetAttachParentActor() ? TEXT("on an Actor") : TEXT("on none"));
	}

	SIMULATE() void Step()
	{
		const int32 Tick = Match::Tick();
		if (Tick == 1) Say(TEXT("begins"));
		if (Tick == 2) SetActorRelativeLocation(FVector(10, 0, 0));
		if (Tick == 3) Say(TEXT("at 10 on it"));
		if (Tick == 3) SetActorRelativeRotation(FRotator(0, 30, 0));
		if (Tick == 4) SetActorRelativeScale3D(FVector(3));
		if (Tick == 5) Say(TEXT("turned by 30, 3 as large"));
		if (Tick == 5) AddActorLocalOffset(FVector(1, 0, 0));
		if (Tick == 6) AddActorLocalRotation(FRotator(0, 15, 0));
		if (Tick == 7) Say(TEXT("1 on and 15 round"));
		if (Tick == 7) SetActorRelativeTransform(FTransform(FRotator(0, 0, 0), FVector(1, 2, 3)));
		if (Tick == 8) Say(TEXT("at 1, 2, 3"));
		if (Tick == 8 && Next) Next->SetActorRelativeLocation(Next->GetRootComponent()->GetRelativeLocation() + FVector(0, 0, 100));
		if (Tick == 9) Say(TEXT("as another puts it"));
		if (Tick == 9 && Cart) AttachToActor(Cart, FAttachmentTransformRules::KeepRelativeTransform);
		if (Tick == 11) Say(TEXT("on the cart, where it was on the shelf"));
		if (Tick == 11 && Cart) DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
		if (Tick == 13) Say(TEXT("on nothing"));
		if (Tick == 40) SetActorRelativeLocation(FVector(4, 5, 6));
		There = GetRootComponent()->GetRelativeLocation();
		Faces = GetRootComponent()->GetRelativeRotation();
	}
};

// On a shelf that's on a cart, which goes
UCLASS()
class AShelfJar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector There = FVector(0, 0, 0);

	SIMULATE() void Look()
	{
		const FVector At = GetActorLocation(), On = GetRootComponent()->GetRelativeLocation();
		There = On;
		if (Match::Tick() != 1 && Match::Tick() != 8) return;
		UE_LOG(LogTemp, Display, TEXT("jar: (%.1f, %.1f, %.1f), there (%.1f, %.1f, %.1f), %s"), At.X, At.Y, At.Z, On.X, On.Y, On.Z, GetAttachParentActor() ? TEXT("on an Actor") : TEXT("on none"));
	}
};

// One whose body simulates from its third tick on: it's let go of
UCLASS()
class AShelfCrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;

	SIMULATE() void Fall()
	{
		if (Match::Tick() == 3) Body->SetSimulatePhysics(true);
		if (Match::Tick() == 2 || Match::Tick() == 5) UE_LOG(LogTemp, Display, TEXT("crate: %.0f, there %.0f"), GetActorLocation().X, GetRootComponent()->GetRelativeLocation().X);
	}
};
