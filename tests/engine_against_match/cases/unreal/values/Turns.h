#pragma once

#include "CoreMinimal.h"
#include "Kismet/KismetMathLibrary.h"
#include "Simulated.h"
#include "Turns.generated.h"

// Rotators, quaternions and transforms of angles that go all the way round
UCLASS()
class ATurns : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Ahead = FVector(0, 0, 0);
	UPROPERTY() FVector Rotated = FVector(0, 0, 0);
	UPROPERTY() FVector Back = FVector(0, 0, 0);
	UPROPERTY() FRotator OfWay = FRotator(0, 0, 0);
	UPROPERTY() FRotator OfQuat = FRotator(0, 0, 0);
	UPROPERTY() FRotator Sum = FRotator(0, 0, 0);
	UPROPERTY() FRotator Normal = FRotator(0, 0, 0);
	UPROPERTY() FRotator Composed = FRotator(0, 0, 0);
	UPROPERTY() FRotator Between = FRotator(0, 0, 0);
	UPROPERTY() FQuat Product = FQuat(0, 0, 0, 1);
	UPROPERTY() FQuat Slerped = FQuat(0, 0, 0, 1);
	UPROPERTY() FQuat About = FQuat(0, 0, 0, 1);
	UPROPERTY() FQuat Inverse = FQuat(0, 0, 0, 1);
	UPROPERTY() float Apart = 0;
	UPROPERTY() float Unwound = 0;
	UPROPERTY() float Delta = 0;
	UPROPERTY() float Clamped = 0;
	UPROPERTY() float Yaw = 0;
	UPROPERTY() float Clamps = 0;
	UPROPERTY() FRotator LooksAt = FRotator(0, 0, 0);
	UPROPERTY() FVector InSpace = FVector(0, 0, 0);
	UPROPERTY() FVector OutOfSpace = FVector(0, 0, 0);
	UPROPERTY() FVector InBoth = FVector(0, 0, 0);
	UPROPERTY() FRotator OfBoth = FRotator(0, 0, 0);

	SIMULATE() void Work()
	{
		Ticks++;
		const FRotator One = FRotator(Ticks * 4 - 100, Ticks * 11, Ticks * 7 - 200);
		const FRotator Two = FRotator(20, -40, 10);
		const FVector Way = FVector(30, -20, 10);
		Ahead = One.Vector() * 100;
		Rotated = One.RotateVector(Way);
		Back = One.UnrotateVector(Way);
		OfWay = Rotated.Rotation();
		OfQuat = One.Quaternion().Rotator();
		Sum = One + Two;
		Normal = One.GetNormalized();
		Composed = UKismetMathLibrary::ComposeRotators(One, Two);
		Between = (One - Two).GetNormalized();
		Product = One.Quaternion() * Two.Quaternion();
		Slerped = FQuat::Slerp(One.Quaternion(), Two.Quaternion(), 0.3f);
		About = FQuat(FVector(0, 0.6f, 0.8f), Ticks * 0.1f);
		Inverse = Product.Inverse();
		Apart = FMath::RadiansToDegrees(One.Quaternion().AngularDistance(Two.Quaternion()));
		Unwound = FMath::UnwindDegrees(Ticks * 47.0f - 900);
		Delta = FMath::FindDeltaAngleDegrees(Ticks * 11.0f, 40.0f);
		Clamped = FRotator::ClampAxis(Ticks * 47.0f - 900);
		Yaw = Normal.Yaw;
		Clamps = FMath::ClampAngle(Ticks * 11.0f, -60.0f, 70.0f);
		LooksAt = UKismetMathLibrary::FindLookAtRotation(FVector(0, 0, 0), Rotated);
		const FTransform Space = FTransform(One, FVector(100, 50, 25), FVector(1, 2, 3));
		const FTransform Other = FTransform(Two, FVector(-10, 20, -30), FVector(2, 2, 2));
		InSpace = Space.TransformPosition(Way);
		OutOfSpace = Space.InverseTransformPosition(Way);
		const FTransform Both = Other * Space;
		InBoth = Both.TransformPosition(Way);
		OfBoth = Both.Rotator();
	}
};
