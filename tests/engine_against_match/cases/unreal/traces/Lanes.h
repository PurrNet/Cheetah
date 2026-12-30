#pragma once

#include "CoreMinimal.h"
#include "Rays.h"
#include "Lanes.generated.h"

UENUM()
enum class ELane : uint8 { WorldStatic, WorldDynamic, Pawn, Visibility, Camera, PhysicsBody, Vehicle, Destructible, Projectile, Hearing };

// A line along its X each tick on one channel, or for one kind of object, as it goes along a row of targets
UCLASS()
class AScout : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AScout() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) ELane Lane = ELane::Visibility;
	UPROPERTY(EditAnywhere) bool bObjects = false;
	UPROPERTY(EditAnywhere) FVector Step = FVector(0, 0, 0);
	UPROPERTY() bool bMet = false;
	UPROPERTY() float Far = 0;
	UPROPERTY() int32 Whom = 0;

	SIMULATE() void Look()
	{
		const FVector From = GetActorLocation();
		const FVector To = From + FVector(1000, 0, 0);
		FHitResult Hit;
		bMet = false;
		if (!bObjects)
		{
			if (Lane == ELane::WorldStatic) bMet = Match::LineTrace(Hit, From, To, this, ECC_WorldStatic);
			if (Lane == ELane::WorldDynamic) bMet = Match::LineTrace(Hit, From, To, this, ECC_WorldDynamic);
			if (Lane == ELane::Pawn) bMet = Match::LineTrace(Hit, From, To, this, ECC_Pawn);
			if (Lane == ELane::Visibility) bMet = Match::LineTrace(Hit, From, To, this, ECC_Visibility);
			if (Lane == ELane::Camera) bMet = Match::LineTrace(Hit, From, To, this, ECC_Camera);
			if (Lane == ELane::PhysicsBody) bMet = Match::LineTrace(Hit, From, To, this, ECC_PhysicsBody);
			if (Lane == ELane::Vehicle) bMet = Match::LineTrace(Hit, From, To, this, ECC_Vehicle);
			if (Lane == ELane::Destructible) bMet = Match::LineTrace(Hit, From, To, this, ECC_Destructible);
			if (Lane == ELane::Projectile) bMet = Match::LineTrace(Hit, From, To, this, ECC_GameTraceChannel1);
			if (Lane == ELane::Hearing) bMet = Match::LineTrace(Hit, From, To, this, ECC_GameTraceChannel2);
		}
		else
		{
			if (Lane == ELane::WorldStatic) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), this);
			if (Lane == ELane::WorldDynamic) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldDynamic), this);
			if (Lane == ELane::Pawn) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_Pawn), this);
			if (Lane == ELane::PhysicsBody) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_PhysicsBody), this);
			if (Lane == ELane::Vehicle) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_Vehicle), this);
			if (Lane == ELane::Destructible) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_Destructible), this);
			if (Lane == ELane::Projectile) bMet = Match::LineTraceForObjects(Hit, From, To, FCollisionObjectQueryParams(ECC_GameTraceChannel1), this);
		}
		const ATarget* Is = bMet ? Cast<ATarget>(Hit.GetActor()) : nullptr;
		Whom = Is ? Is->Number : 0;
		Far = bMet ? Hit.Distance : -1;
		SetActorLocation(From + Step);
	}
};
