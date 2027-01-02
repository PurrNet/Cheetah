#include "Sums.h"

void ASums::Work()
{
	for (int32 i = 0; i < 13; i++)
	{
		const float X = -3 + i * 0.5f;
		Wholes.Add(FMath::RoundToInt(X));
		Wholes.Add(FMath::RoundToInt32(X * 1.1f));
		Wholes.Add(FMath::TruncToInt(X));
		Wholes.Add(FMath::IsNearlyEqual(X, 0.505f, 0.01f) ? 1 : 0);
		Wholes.Add(FMath::IsNearlyEqual(X, 1.0f) ? 1 : 0);
		Wholes.Add(FMath::IsNearlyZero(X * 0.00001f) ? 1 : 0);
		Wholes.Add(FMath::IsNearlyZero(X, 0.6f) ? 1 : 0);
		Wholes.Add(FMath::Max3(i, 4, 6) + FMath::Min3(i, 4, 6) * 100);
		Wholes.Add(FMath::Sign(i - 6));
		Numbers.Add(FMath::RoundToFloat(X));
		Numbers.Add(FMath::TruncToFloat(X * 1.3f));
		Numbers.Add(FMath::Frac(X * 1.3f));
		Numbers.Add(FMath::Fmod(X, 0.7f));
		Numbers.Add(FMath::Sign(X));
		Numbers.Add(FMath::Wrap(X, -1.0f, 1.25f));
		Numbers.Add(FMath::GridSnap(X, 0.4f));
		Numbers.Add(FMath::UnwindDegrees(X * 300));
		Numbers.Add(FMath::FindDeltaAngleDegrees(X * 100, 170.0f));
		Numbers.Add(FMath::ClampAngle(X * 100, -45.0f, 60.0f));
		Numbers.Add(FMath::SmoothStep(-2.0f, 2.0f, X));
		Numbers.Add(FMath::GetMappedRangeValueClamped(FVector2D(-1, 2), FVector2D(10, 20), X));
		Numbers.Add(FMath::GetMappedRangeValueUnclamped(FVector2D(-1, 2), FVector2D(10, 20), X));
		Numbers.Add(FMath::GetRangePct(-3.0f, 5.0f, X));
		Numbers.Add(FMath::FInterpTo(X, 4.0f, 0.1f, 3.0f));
		Numbers.Add(FMath::FInterpTo(X, 4.0f, 0.1f, 0.0f));
		Numbers.Add(FMath::FInterpConstantTo(X, 1.2f, 0.1f, 3.0f));
		const float Alpha = i / 12.0f;
		Numbers.Add(FMath::InterpEaseIn(1.0f, 3.0f, Alpha, 2.0f));
		Numbers.Add(FMath::InterpEaseOut(1.0f, 3.0f, Alpha, 2.0f));
		Numbers.Add(FMath::InterpEaseInOut(1.0f, 3.0f, Alpha, 2.0f));
		Numbers.Add(FMath::InvSqrt(X + 4));
		const uint8 Few = static_cast<uint8>(i), Many = 250; // As the editor writes a graph's sums of Bytes
		Wholes.Add(static_cast<uint8>((Few - 6)));
		Wholes.Add(static_cast<uint8>((Few + Many)));
		Wholes.Add(static_cast<uint8>((Few * Many)));
		Wholes.Add(static_cast<uint8>((5 - 14)));
		uint8 Late = i > 6; // A bool is 1 or 0
		Late += Few == 3;
		Wholes.Add(Late);
		Vectors(X);
		Turns(X);
	}
	Places.Add(FMath::VInterpTo(FVector(1, 2, 3), FVector(1, 2, 3.001f), 0.1f, 1.0f));
	Places.Add(FVector(0, 0, 0).GetClampedToMaxSize(5));
	Places.Add(FVector(0, 0, 2).Rotation().Vector());
}

void ASums::Vectors(float X)
{
	const FVector A(X, 1 - X, 0.5f * X);
	const FVector B(0.6f, 0, 0.8f);
	Places.Add(FMath::VInterpTo(A, B, 0.1f, 3.0f));
	Places.Add(FMath::VInterpConstantTo(A, B, 0.1f, 3.0f));
	Places.Add(FMath::InterpEaseInOut(A, B, 0.3f, 2.0f));
	Places.Add(A.GetClampedToMaxSize(1.5f));
	Places.Add(A.GetClampedToMaxSize2D(1.5f));
	Places.Add(A.GetClampedToSize(2.0f, 2.5f));
	Places.Add(A.ProjectOnTo(FVector(1, 2, 3)));
	Places.Add(A.ProjectOnToNormal(B));
	Places.Add(A.RotateAngleAxis(X * 40, B));
	Places.Add(A.GetAbs());
	Places.Add(FVector::VectorPlaneProject(A, B));
	Places.Add(A.Rotation().Vector());
	Places.Add(A.ToOrientationQuat().GetUpVector());
	const FVector2D Flat = FMath::Vector2DInterpTo(FVector2D(X, 2), FVector2D(1, X), 0.1f, 3.0f);
	const FVector2D Steady = FMath::Vector2DInterpConstantTo(FVector2D(X, 2), FVector2D(1, X), 0.1f, 3.0f);
	const FVector2D Turned = FVector2D(X, 2).GetRotated(30);
	Places.Add(FVector(Flat.X, Flat.Y, Steady.X));
	Places.Add(FVector(Steady.Y, Turned.X, Turned.Y));
	const FRotator From(X * 20, X * 100, X * 30);
	const FRotator To(10, 170, -20);
	Places.Add(FMath::RInterpTo(From, To, 0.1f, 3.0f).Vector());
	Places.Add(FMath::RInterpTo(From, To, 0.1f, 3.0f).Quaternion().GetUpVector());
	Places.Add(FMath::RInterpConstantTo(From, To, 0.1f, 90.0f).Vector());
	Places.Add(FMath::RInterpConstantTo(From, To, 0.1f, 90.0f).Quaternion().GetUpVector());
	Numbers.Add(FVector::Dist2D(A, B));
	Numbers.Add(FVector::DistSquared2D(A, B));
	Numbers.Add(FVector2D::CrossProduct(FVector2D(X, 2), FVector2D(1, X)));
	Wholes.Add(A.Equals(FVector(1, 0, 0.5f)) ? 1 : 0);
	Wholes.Add(A.Equals(FVector(1, 0, 0), 0.6f) ? 1 : 0);
	Wholes.Add(A.IsNearlyZero(1.6f) ? 1 : 0);
	Wholes.Add(A.GetSafeNormal().IsNormalized() ? 1 : 0);
	// With a tolerance, which some of these are shorter than and some just as long as
	const FVector2D Short(X, 2);
	const FVector2D Unit = Short.GetSafeNormal(5.0f);
	FVector2D Made = Short;
	Wholes.Add(Made.Normalize(5.0f) ? 1 : 0);
	FVector Kept = A;
	Wholes.Add(Kept.Normalize(1.5f) ? 1 : 0);
	FQuat Turn(0.5f * X, 0, 0, 1);
	Wholes.Add(Turn == FQuat::Identity ? 1 : 0);
	Wholes.Add(Turn != FQuat::Identity ? 1 : 0);
	Places.Add(A.GetSafeNormal(1.5f));
	Places.Add(A.GetSafeNormal2D(5.0f));
	Places.Add(FVector(Unit.X, Unit.Y, Made.X));
	Places.Add(Kept);
	Places.Add(Turn.GetNormalized(2.0f).RotateVector(FVector(0, 1, 0)));
	Turn.Normalize(2.0f);
	Places.Add(Turn.RotateVector(FVector(0, 0, 1)));
	Places.Add(FQuat(0.00001f * X, 0, 0, 0).GetNormalized().RotateVector(FVector(0, 1, 0))); // (too short with no tolerance said, too)
	Places.Add(FQuat::FindBetweenVectors(FVector(0.005f, 0, 0), FVector(0, 0.005f, 0)).RotateVector(FVector(1, 0, 0)));
	Places.Add(FMath::GetReflectionVector(A, FVector(0, 0, 0.00005f)));
}

void ASums::Angles(const FRotator& R)
{
	Places.Add(FVector(R.Pitch, R.Yaw, R.Roll));
}

void ASums::Turns(float X)
{
	const FRotator A(X * 20, X * 100, X * 30);
	const FRotator B(10, 170, -20);
	Angles(A);
	Angles(A + B);
	Angles(A - B);
	Angles(Rate * 0.1f);
	Angles(0.5f * A);
	Angles((A * 2.0f).GetNormalized());
	Angles((A - B).GetDenormalized());
	Angles(A.Quaternion().Rotator());
	Angles(FRotator(B.Quaternion()));
	Angles(B.GetInverse());
	Angles(FMath::RInterpTo(A, B, 0.1f, 3.0f));
	Angles(FMath::RInterpConstantTo(A, B, 0.1f, 90.0f));
	Angles(FMath::Lerp(A, B, 0.25f));
	Angles(FQuat::Slerp(A.Quaternion(), B.Quaternion(), 0.25f).Rotator());
	Angles(FVector(X, 1 - X, 0.5f * X).Rotation());
	Places.Add(A.RotateVector(FVector(1, 2, 3)));
	Places.Add(A.UnrotateVector(FVector(1, 2, 3)));
	Places.Add(A.Vector());
	Look.Yaw += X * 100;
	Look.Pitch = FMath::Clamp(Look.Pitch + X * 30, -89.0f, 89.0f);
	Look += FRotator(0, 10, 1);
	Look *= 0.9f;
	Angles(Look);
	FRotator Level = A;
	Level.Pitch = 0;
	Level.Roll = 0;
	Places.Add(Level.Vector());
	Numbers.Add(FRotator::NormalizeAxis(X * 180));
	Numbers.Add(FRotator::ClampAxis(X * 180));
	Wholes.Add(A.Equals(A + FRotator(360, -360, 720)) ? 1 : 0);
	Wholes.Add(A.Equals(B, 60.0f) ? 1 : 0);
	Wholes.Add((A * 0).IsZero() ? 1 : 0);
	Wholes.Add(A.IsNearlyZero(45.0f) ? 1 : 0);
	Wholes.Add(A == B || A != FRotator(A.Pitch, A.Yaw, A.Roll) ? 1 : 0);
	SetActorRotation(FRotator(20, X * 50, -10));
	Numbers.Add(GetActorRotation().Yaw);
	FRotator Now = GetActorRotation();
	Now.Yaw += 15;
	SetActorRotation(Now);
	Angles(GetActorRotation());
	SetActorRotation(FRotator::ZeroRotator);
}
