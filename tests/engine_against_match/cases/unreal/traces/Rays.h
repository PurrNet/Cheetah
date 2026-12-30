#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Rays.generated.h"

UENUM()
enum class ECast : uint8 { Line, Sphere, Box, Capsule };

// Something with a number that traces meet. It is still, and simulates nothing
UCLASS()
class ATarget : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATarget()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(20, 100, 100));
		Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		SetRootComponent(Shape);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(EditAnywhere) int32 Number = 0;
};

UCLASS()
class ARoundTarget : public ATarget
{
	GENERATED_BODY()
public:
	ARoundTarget()
	{
		Ball = CreateDefaultSubobject<USphereComponent>(TEXT("Ball"));
		Ball->InitSphereRadius(60);
		Ball->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Ball->SetupAttachment(Shape);
		Ball->SetRelativeLocation(FVector(-60, 0, 60));
		Pill = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Pill"));
		Pill->InitCapsuleSize(30, 80);
		Pill->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Pill->SetupAttachment(Shape);
		Pill->SetRelativeLocationAndRotation(FVector(-80, -40, -40), FRotator(0, 0, 60));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Ball;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Pill;
};

// Traces along its X each tick, and goes up and across as it does
UCLASS()
class ASight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASight()
	{
		Shape = CreateDefaultSubobject<USphereComponent>(TEXT("Shape"));
		Shape->InitSphereRadius(10);
		Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		SetRootComponent(Shape);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Shape;
	UPROPERTY(EditAnywhere) ECast Kind = ECast::Line;
	UPROPERTY(EditAnywhere) float Radius = 25;
	UPROPERTY(EditAnywhere) float Long = 1000;
	UPROPERTY(EditAnywhere) FVector Step = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FRotator Tilt = FRotator(0, 0, 0); // A box's own
	UPROPERTY(EditAnywhere) bool bMulti = false; // Through what overlaps, on Visibility
	UPROPERTY(EditAnywhere) bool bObjects = false; // ...and for every kind of object
	UPROPERTY() bool bMet = false;
	UPROPERTY() bool bBlocks = false;
	UPROPERTY() float Far = 0;
	UPROPERTY() float Time = 0;
	UPROPERTY() FVector Stops = FVector(0, 0, 0);
	UPROPERTY() FVector Meets = FVector(0, 0, 0);
	UPROPERTY() FVector Way = FVector(0, 0, 0);
	UPROPERTY() int32 Whom = 0;
	UPROPERTY() int32 Many = 0;
	UPROPERTY() int64 Order = 0; // Two digits a hit: twice its number, and one more where it blocks

	SIMULATE() void Look()
	{
		const FVector From = GetActorLocation();
		const FVector To = From + GetActorForwardVector() * Long;
		const FVector Half = FVector(Radius, Radius, Radius * 2);
		FHitResult Hit;
		TArray<FHitResult> Hits;
		bMet = false;
		if (!bMulti)
		{
			if (Kind == ECast::Line) bMet = Match::LineTrace(Hit, From, To, this);
			if (Kind == ECast::Sphere) bMet = Match::SphereTrace(Hit, From, To, Radius, this);
			if (Kind == ECast::Box) bMet = Match::BoxTrace(Hit, From, To, Half, Tilt, this);
			if (Kind == ECast::Capsule) bMet = Match::CapsuleTrace(Hit, From, To, Radius, Radius * 3, this);
		}
		if (bMulti && !bObjects)
		{
			if (Kind == ECast::Line) bMet = Match::LineTraceMulti(Hits, From, To, this);
			if (Kind == ECast::Sphere) bMet = Match::SphereTraceMulti(Hits, From, To, Radius, this);
			if (Kind == ECast::Box) bMet = Match::BoxTraceMulti(Hits, From, To, Half, Tilt, this);
			if (Kind == ECast::Capsule) bMet = Match::CapsuleTraceMulti(Hits, From, To, Radius, Radius * 3, this);
		}
		if (bMulti && bObjects)
		{
			if (Kind == ECast::Line) bMet = Match::LineTraceMultiForObjects(Hits, From, To, FCollisionObjectQueryParams::AllObjects, this);
			if (Kind == ECast::Sphere) bMet = Match::SphereTraceMultiForObjects(Hits, From, To, Radius, FCollisionObjectQueryParams::AllObjects, this);
			if (Kind == ECast::Box) bMet = Match::BoxTraceMultiForObjects(Hits, From, To, Half, Tilt, FCollisionObjectQueryParams::AllObjects, this);
			if (Kind == ECast::Capsule) bMet = Match::CapsuleTraceMultiForObjects(Hits, From, To, Radius, Radius * 3, FCollisionObjectQueryParams::AllObjects, this);
		}
		Order = 0;
		Many = Hits.Num();
		for (const FHitResult& One : Hits) Order = Order * 100 + NumberOf(One.GetActor()) * 2 + (One.bBlockingHit ? 1 : 0);
		if (Many > 0) Hit = Hits.Last();
		bBlocks = Hit.bBlockingHit;
		Far = bMet || Many > 0 ? Hit.Distance : -1;
		Time = Hit.Time * 100;
		Stops = bMet || Many > 0 ? Hit.Location : From;
		Meets = bMet || Many > 0 ? Hit.ImpactPoint : From;
		Way = Hit.ImpactNormal * 100;
		Whom = NumberOf(Hit.GetActor());
		SetActorLocation(From + Step);
	}
	int32 NumberOf(const AActor* One) const
	{
		const ATarget* Is = Cast<ATarget>(One);
		return Is ? Is->Number : 0;
	}
};

// Who overlaps a shape where it stands, by their numbers
UCLASS()
class AFeeler : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFeeler() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) ECast Kind = ECast::Sphere;
	UPROPERTY(EditAnywhere) FVector Step = FVector(0, 0, 0);
	UPROPERTY() int32 Many = 0;
	UPROPERTY() int32 Sum = 0;
	SIMULATE() void Feel()
	{
		TArray<ATarget*> Found;
		if (Kind == ECast::Sphere) Match::SphereOverlapActors(Found, GetActorLocation(), 80, this);
		if (Kind == ECast::Box) Match::BoxOverlapActors(Found, GetActorLocation(), FVector(80, 40, 20), this);
		if (Kind == ECast::Capsule) Match::CapsuleOverlapActors(Found, GetActorLocation(), 40, 90, this);
		Many = Found.Num();
		Sum = 0;
		for (const ATarget* One : Found) Sum += One->Number;
		AddActorWorldOffset(Step);
	}
};
