#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Vectors.generated.h"

// What a game does with vectors
UCLASS()
class AVectors : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Safe = FVector(0, 0, 0);
	UPROPERTY() FVector Safe2D = FVector(0, 0, 0);
	UPROPERTY() FVector Normalized = FVector(0, 0, 0);
	UPROPERTY() bool bDid = false;
	UPROPERTY() float Size = 0;
	UPROPERTY() float Size2D = 0;
	UPROPERTY() float Dist = 0;
	UPROPERTY() float DistXY = 0;
	UPROPERTY() float Dot = 0;
	UPROPERTY() FVector Cross = FVector(0, 0, 0);
	UPROPERTY() FVector Project = FVector(0, 0, 0);
	UPROPERTY() FVector OnPlane = FVector(0, 0, 0);
	UPROPERTY() FVector Mirror = FVector(0, 0, 0);
	UPROPERTY() FVector Reflect = FVector(0, 0, 0);
	UPROPERTY() FVector Clamped = FVector(0, 0, 0);
	UPROPERTY() FVector Clamped2D = FVector(0, 0, 0);
	UPROPERTY() FVector About = FVector(0, 0, 0);
	UPROPERTY() FVector Lerped = FVector(0, 0, 0);
	UPROPERTY() FVector Interped = FVector(100, 0, 0);
	UPROPERTY() FVector InterpedConstant = FVector(100, 0, 0);
	UPROPERTY() float Follows = 0;
	UPROPERTY() float FollowsConstant = 0;
	UPROPERTY() FRotator Turns = FRotator(0, 170, 0);
	UPROPERTY() FRotator TurnsConstant = FRotator(0, 170, 0);
	UPROPERTY() FVector Snapped = FVector(0, 0, 0);
	UPROPERTY() FVector Smallest = FVector(0, 0, 0);
	UPROPERTY() float Largest = 0;
	UPROPERTY() bool bNear = false;
	UPROPERTY() bool bSame = false;
	UPROPERTY() float OnSegment = 0;
	UPROPERTY() FVector Closest = FVector(0, 0, 0);

	SIMULATE() void Work()
	{
		Ticks++;
		const FVector One = FVector((Ticks - 30) * 10, 40 - Ticks * 3, (Ticks % 7) * 5 - 15);
		const FVector Two = FVector(20, -30, 40);
		const FVector Up = FVector(0, 0.6f, 0.8f);
		const FVector Tiny = Two * (Ticks * 0.00001f);
		Safe = Tiny.GetSafeNormal() * 100;
		Safe2D = One.GetSafeNormal2D() * 100;
		Normalized = Tiny;
		bDid = Normalized.Normalize(0.0001f);
		Size = One.Size();
		Size2D = One.Size2D();
		Dist = FVector::Dist(One, Two);
		DistXY = FVector::DistXY(One, Two);
		Dot = FVector::DotProduct(One, Two);
		Cross = FVector::CrossProduct(One, Two);
		Project = One.ProjectOnTo(Two);
		OnPlane = FVector::VectorPlaneProject(One, Up);
		Mirror = One.MirrorByVector(Up);
		Reflect = FMath::GetReflectionVector(One, Up);
		Clamped = One.GetClampedToMaxSize(100);
		Clamped2D = One.GetClampedToMaxSize2D(50);
		About = One.RotateAngleAxis(Ticks * 6, Up);
		Lerped = FMath::Lerp(One, Two, 0.25f);
		Interped = FMath::VInterpTo(Interped, One, Match::DeltaTime(), 3);
		InterpedConstant = FMath::VInterpConstantTo(InterpedConstant, One, Match::DeltaTime(), 100);
		Follows = FMath::FInterpTo(Follows, One.X, Match::DeltaTime(), 5);
		FollowsConstant = FMath::FInterpConstantTo(FollowsConstant, One.X, Match::DeltaTime(), 300);
		Turns = FMath::RInterpTo(Turns, FRotator(10, -120, 0), Match::DeltaTime(), 4);
		TurnsConstant = FMath::RInterpConstantTo(TurnsConstant, FRotator(10, -120, 0), Match::DeltaTime(), 90);
		Snapped = One.GridSnap(25);
		Smallest = One.ComponentMin(Two);
		Largest = One.GetAbsMax();
		bNear = One.Equals(Two, 60);
		bSame = One.IsNearlyZero(20);
		Closest = FMath::ClosestPointOnSegment(One, FVector(-50, 0, 0), Two);
		OnSegment = FMath::PointDistToSegment(One, FVector(-50, 0, 0), Two);
	}
};
