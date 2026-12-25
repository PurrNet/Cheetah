#include "Abacus.h"

using K = UKismetMathLibrary;

void AAbacus::Work()
{
	Numbers();
	Eases();
	Averages();
	Lists();
	Ways();
	Boxes();
	Vectors();
	Pairs();
	Quats();
	Edges();
	Sides();
}

// What's one beside an operator in C++, and is written as several to the match
void AAbacus::Sides()
{
	const int32 A = 7, B = 2;
	const FString Name = TEXT("Abe"), None;
	const bool bOff = A < B;
	Say(TEXT("by a sum"), 10.0f / float(A + B));
	Say(TEXT("less a difference"), 10.0f - float(A - B));
	Say(TEXT("by a double"), 100.0 / double(A + B));
	Say(TEXT("by one made as C does"), 10.0f / (float)(A + B));
	Say(TEXT("by a shift"), 3.0f / float(1 << B));
	Say(TEXT("scaled"), FVector(1, 2, 3) * float(A - B));
	Say(TEXT("scaled first"), double(A + B) * FVector(1, 2, 3));
	Say(TEXT("a part"), float(A) / B);
	Say(TEXT("a part of doubles"), double(A) / B);
	Say(TEXT("a part, whole"), A / B);
	const int32 Many = 2000000000;
	Say(TEXT("past 32 bits"), double(int64(Many) * B));
	Say(TEXT("past them by a sum"), double(int64(Many) + Many));
	Say(TEXT("past them by a shift"), double(int64(A) << 40));
	Say(TEXT("made by a function"), double(Wide(Many) * B));
	Say(TEXT("of a byte"), double(int64(uint8(200)) << 24));
	Say(TEXT("in a double"), double(16777217) + 1);
	Say(TEXT("a part of numbers written"), float(7) / 2 + double(9) / B);
	Say(TEXT("a part of what's kept"), A / Full + A / Fours);
	Say(TEXT("a part of what's given"), Part(A) + Part(5) + Part(uint8(3)));
	Say(TEXT("a flag's part"), float(!bOff) / B);
	Say(TEXT("told to be floats"), FMath::Max<float>(A, B) / B + FMath::Clamp<float>(A, 0, 5) / B + FMath::Max3<float>(1, B, A) / B + FMath::Square<float>(3) / B);
	Say(TEXT("told by a cast"), FMath::Max(float(A), 1) / B + FMath::Abs(float(-A)) / B);
	Say(TEXT("ints stay ints"), FMath::Square(A) / B + FMath::Lerp(0, 9, 0.55f) + FMath::Max(A, B) / B);
	const auto Float = [](int32 Of) -> float { return Of; };
	Say(TEXT("as it's asked"), Float(A) / B);
	Say(TEXT("picked"), (bOff ? 1 : 3) / 2 + (bOff ? 1.0f : 3) / 2);
	Say(TEXT("less a cast"), A - static_cast<int32>(2.5f + B));
	Say(TEXT("has a name"), bOff == Name.IsEmpty());
	Say(TEXT("has none"), bOff != None.IsEmpty());
	Say(TEXT("has a bit"), bOff == bool(A & 4));
	Say(TEXT("hasn't one"), bool(A & 8) == bOff);
	Say(TEXT("turned round"), !bool(A & 8));
	Say(TEXT("below it"), -float(A - B));
	Say(TEXT("of both"), (A > B) == (Name.Len() > 2 && !None.IsEmpty()));
}

void AAbacus::Numbers()
{
	Say(TEXT("lerp"), K::Lerp(2, 6, 0.25));
	Say(TEXT("divided"), K::SafeDivide(7, 2));
	Say(TEXT("by nothing"), K::SafeDivide(7, 0));
	Say(TEXT("left"), K::GenericPercent_FloatFloat(-7.5, 2));
	Say(TEXT("long side"), K::Hypotenuse(3, 4));
	Say(TEXT("log"), K::Log(9, 3));
	double Left = 0;
	Say(TEXT("times"), K::FMod(-7.5, 2, Left));
	Say(TEXT("and"), Left);
	Say(TEXT("times"), static_cast<int32>(K::FMod64(20.5, 3, Left)));
	Say(TEXT("and"), Left);
	Said.Add(FString::Printf(TEXT("%lld %lld %lld %lld"), K::FFloor64(-2.5), K::FCeil64(-2.5), K::Round64(-2.5), K::Round64(5000000000.5)));
	Said.Add(FString::Printf(TEXT("%d %d %d %d"), K::Wrap(7, 0, 5), K::Wrap(-1, 0, 5), K::Wrap(3, 0, 5), K::Wrap(10, 0, 5)));
	Say(TEXT("sin"), K::DegSin(30));
	Say(TEXT("cos"), K::DegCos(60));
	Say(TEXT("tan"), K::DegTan(45));
	Say(TEXT("asin"), K::DegAsin(0.5));
	Say(TEXT("acos"), K::DegAcos(0.5));
	Say(TEXT("atan"), K::DegAtan(1));
	Say(TEXT("atan2"), K::DegAtan2(1, -1));
	Say(TEXT("in range"), K::InRange_FloatFloat(5, 5, 7));
	Say(TEXT("not in it"), K::InRange_FloatFloat(5, 5, 7, false, true));
	Say(TEXT("of its range"), K::NormalizeToRange(3, 1, 9));
	Say(TEXT("mapped"), K::MapRangeClamped(3, 0, 2, 10, 20));
	Say(TEXT("mapped past"), K::MapRangeUnclamped(3, 0, 2, 10, 20));
	Say(TEXT("to"), K::FInterpTo(1, 5, 0.1, 2));
	Say(TEXT("steady"), K::FInterpTo_Constant(1, 5, 0.1, 2));
	Say(TEXT("base 3"), FMath::LogX(3.0f, 81.0f));
	Say(TEXT("base 2"), FMath::Log2(8.0f));
	Say(TEXT("pulse"), FMath::MakePulsatingValue(0.3, 1.5f, 0.2f));
	Say(TEXT("turned"), FMath::FixedTurn(350, 20, 15));
	Say(TEXT("turned back"), FMath::FixedTurn(20, 350, 15));
	Say(TEXT("turned there"), FMath::FixedTurn(100, 120, 45));
	Say(TEXT("beads"), Beads(EBead::Green));
	Said.Add(FString::Printf(TEXT("%d %d"), K::Convert2DTo1D(FIntPoint(3, 2), 5), K::Convert3DTo1D(FIntVector(1, 2, 3), 4, 5)));
	Said.Add(FString::Printf(TEXT("%s, %s"), *K::Convert1DTo2D(13, 5).ToString(), *K::Convert1DTo3D(69, 4, 5).ToString()));
}

void AAbacus::Eases()
{
	const EEasingFunc::Type All[] = { EEasingFunc::Linear, EEasingFunc::Step, EEasingFunc::SinusoidalIn, EEasingFunc::SinusoidalOut, EEasingFunc::SinusoidalInOut, EEasingFunc::EaseIn, EEasingFunc::EaseOut,
		EEasingFunc::EaseInOut, EEasingFunc::ExpoIn, EEasingFunc::ExpoOut, EEasingFunc::ExpoInOut, EEasingFunc::CircularIn, EEasingFunc::CircularOut, EEasingFunc::CircularInOut };
	for (EEasingFunc::Type Each : All)
	{
		Say(TEXT("eased"), K::Ease(0, 100, 0.3, Each, 3, 5));
		Say(TEXT("  and"), K::Ease(0, 100, 0.8, Each, 3, 5));
	}
	Say(TEXT("a place"), K::VEase(FVector(1, 2, 3), FVector(5, 6, 9), 0.3f, Easing));
	Say(TEXT("a turn"), K::REase(FRotator(0, 10, 0), FRotator(0, 90, 0), 0.3f, true, EEasingFunc::EaseIn));
	Say(TEXT("both"), K::TEase(FTransform(FVector(1, 2, 3)), FTransform(FRotator(0, 90, 0), FVector(5, 6, 9)), 0.3f, EEasingFunc::EaseOut));
	Say(TEXT("in and out"), K::FInterpEaseInOut(0, 10, 0.3, 2));
	Say(TEXT("a sine of places"), FMath::InterpSinInOut(FVector(1, 2, 3), FVector(5, 6, 9), 0.7f));
	Say(TEXT("a line of places"), K::VLerp(FVector(1, 2, 3), FVector(5, 6, 9), 0.7f));
	Eased = K::Ease(0, 1, 0.25, Easing);
	Say(TEXT("kept"), Eased);
}

void AAbacus::Averages()
{
	Say(TEXT("near"), K::WeightedMovingAverage_Float(10, 2, 0.25f));
	Say(TEXT("near it"), K::WeightedMovingAverage_FVector(FVector(10, 0, 4), FVector(2, 2, 2), 0.25f));
	Say(TEXT("nearly so"), K::WeightedMovingAverage_FRotator(FRotator(10, 170, 0), FRotator(0, 10, 0), 0.5f));
	Say(TEXT("by how far"), K::DynamicWeightedMovingAverage_Float(10, 2, 16, 0.1f, 0.9f));
	Say(TEXT("each by how far"), K::DynamicWeightedMovingAverage_FVector(FVector(10, 0, 4), FVector(2, 2, 2), 16, 0.1f, 0.9f));
	Say(TEXT("each angle"), K::DynamicWeightedMovingAverage_FRotator(FRotator(10, 0, 4), FRotator(2, 2, 2), 16, 0.1f, 0.9f));
	Say(TEXT("a place later"), K::VInterpTo(FVector(1, 2, 3), FVector(5, 6, 9), 0.1f, 2));
	Say(TEXT("a place steadily"), K::VInterpTo_Constant(FVector(1, 2, 3), FVector(5, 6, 9), 0.1f, 2));
	Say(TEXT("a turn later"), K::RInterpTo(FRotator(0, 10, 0), FRotator(0, 90, 0), 0.1f, 2));
	Say(TEXT("a turn steadily"), K::RInterpTo_Constant(FRotator(0, 10, 0), FRotator(0, 90, 0), 0.1f, 20));
}

void AAbacus::Lists()
{
	const TArray<int32> Whole = { 4, -2, 9, 9, 1, 3 };
	const TArray<float> Parts = { 4.5f, -2.5f, 9.5f };
	const TArray<uint8> Bytes = { 40, 20, 90 };
	int32 At = 0, Most = 0;
	float Part = 0;
	uint8 Byte = 0;
	K::MaxOfIntArray(Whole, At, Most);
	Said.Add(FString::Printf(TEXT("most %d at %d"), Most, At));
	K::MinOfIntArray(Whole, At, Most);
	Said.Add(FString::Printf(TEXT("least %d at %d"), Most, At));
	K::MaxOfFloatArray(Parts, At, Part);
	Said.Add(FString::Printf(TEXT("most %.1f at %d"), Part, At));
	K::MinOfFloatArray(Parts, At, Part);
	Said.Add(FString::Printf(TEXT("least %.1f at %d"), Part, At));
	K::MaxOfByteArray(Bytes, At, Byte);
	Said.Add(FString::Printf(TEXT("most %d at %d"), Byte, At));
	K::MinOfByteArray(Bytes, At, Byte);
	Said.Add(FString::Printf(TEXT("least %d at %d"), Byte, At));
	K::MedianOfIntArray(Whole, Part);
	Say(TEXT("middle"), Part);
	K::AverageOfIntArray(Whole, Part);
	Say(TEXT("average"), Part);
	const TArray<FVector> Points = { FVector(0), FVector(10, 0, 0), FVector(0, 10, 0), FVector(10, 10, 0) };
	Say(TEXT("middle of them"), K::GetVectorArrayAverage(Points));
	Say(TEXT("flat"), K::PointsAreCoplanar(Points));
	TArray<int32> None;
	K::MaxOfIntArray(None, At, Most);
	Said.Add(FString::Printf(TEXT("none %d at %d"), Most, At));
}

void AAbacus::Ways()
{
	Say(TEXT("way"), K::CreateVectorFromYawPitch(30, 60, 10));
	float Yaw = 0, Pitch = 0;
	K::GetYawPitchFromVector(FVector(1, 2, 3), Yaw, Pitch);
	Say(TEXT("its yaw"), Yaw);
	Say(TEXT("its pitch"), Pitch);
	K::GetAzimuthAndElevation(FVector(1, -2, 3), FTransform(FRotator(10, 20, 30)), Yaw, Pitch);
	Say(TEXT("beside"), Yaw);
	Say(TEXT("above"), Pitch);
	FVector X, Y, Z;
	K::GetAxes(FRotator(10, 20, 30), X, Y, Z);
	Say(TEXT("x"), X);
	Say(TEXT("y"), Y);
	K::BreakRotIntoAxes(FRotator(-10, 120, 30), X, Y, Z);
	Say(TEXT("z"), Z);
	Say(TEXT("rotated"), K::GreaterGreater_VectorRotator(FVector(1, 2, 3), FRotator(10, 20, 30)));
	Say(TEXT("unrotated"), K::LessLess_VectorRotator(FVector(1, 2, 3), FRotator(10, 20, 30)));
	Say(TEXT("about"), K::RotateAngleAxis(FVector(1, 2, 3), 90, FVector(0, 0, 1)));
	Say(TEXT("on the line"), K::FindClosestPointOnLine(FVector(5, 5, 0), FVector(1, 0, 0), FVector(3, 0, 0)));
	Say(TEXT("on the segment"), K::FindClosestPointOnSegment(FVector(5, 5, 0), FVector(1, 0, 0), FVector(3, 0, 0)));
	Say(TEXT("from the segment"), K::GetPointDistanceToSegment(FVector(5, 5, 0), FVector(1, 0, 0), FVector(3, 0, 0)));
	Say(TEXT("from the line"), K::GetPointDistanceToLine(FVector(5, 5, 0), FVector(1, 0, 0), FVector(3, 0, 0)));
	Say(TEXT("bounced"), K::GetReflectionVector(FVector(1, 2, -3), FVector(0, 0, 2)));
	Say(TEXT("mirrored"), K::MirrorVectorByNormal(FVector(1, 2, -3), FVector(1, 1, 0)));
	Say(TEXT("on the floor"), K::ProjectPointOnToPlane(FVector(1, 2, 8), FVector(0, 0, 3), FVector(0, 0, 1)));
	K::GetSlopeDegreeAngles(FVector(0, 1, 0), FVector(0.6f, 0, 0.8f), FVector(0, 0, 1), Pitch, Yaw);
	Say(TEXT("up"), Pitch);
	Say(TEXT("aside"), Yaw);
	float At = 0;
	FVector Where;
	Say(TEXT("through"), K::LinePlaneIntersection_OriginNormal(FVector(0, 0, 10), FVector(10, 0, -10), FVector(0, 0, 5), FVector(0, 0, 1), At, Where));
	Say(TEXT("  at"), At);
	Say(TEXT("  where"), Where);
	Say(TEXT("beside it"), K::LinePlaneIntersection_OriginNormal(FVector(0, 0, 10), FVector(10, 0, 10), FVector(0, 0, 5), FVector(0, 0, 1), At, Where));
	Say(TEXT("  at"), At);
}

void AAbacus::Boxes()
{
	Say(TEXT("inside"), K::IsPointInBox(FVector(1, 2, 3), FVector(0), FVector(3, 3, 3)));
	Say(TEXT("outside"), K::IsPointInBox(FVector(1, 2, 4), FVector(0), FVector(3, 3, 3)));
	Say(TEXT("in the crate"), K::IsPointInBoxWithTransform(FVector(12, 0, 0), FTransform(FRotator(0, 45, 0), FVector(10, 0, 0)), FVector(1.5f, 1.5f, 1)));
	FVector One, Other;
	K::FindNearestPointsOnLineSegments(FVector(0, 0, 0), FVector(10, 0, 0), FVector(4, 5, 5), FVector(4, 5, -5), One, Other);
	Say(TEXT("near"), One);
	Say(TEXT("  and"), Other);
	K::FindNearestPointsOnLineSegments(FVector(0, 0, 0), FVector(10, 0, 0), FVector(14, 5, 5), FVector(20, 9, 5), One, Other);
	Say(TEXT("ends"), One);
	Say(TEXT("  and"), Other);
	K::FindNearestPointsOnLineSegments(FVector(0, 0, 0), FVector(10, 0, 0), FVector(2, 5, 0), FVector(6, 5, 0), One, Other);
	Say(TEXT("beside each other"), One);
	Say(TEXT("  and"), Other);
	K::FindNearestPointsOnLineSegments(FVector(3, 1, 0), FVector(3, 1, 0), FVector(2, 5, 0), FVector(6, 5, 0), One, Other);
	Say(TEXT("a point"), One);
	Say(TEXT("  and"), Other);
}

void AAbacus::Vectors()
{
	const FVector V(3, -4, 12);
	Say(TEXT("snapped"), FVector(13, -7, 2).GridSnap(5));
	Say(TEXT("in a cube"), V.BoundToCube(5));
	Say(TEXT("in a box"), V.BoundToBox(FVector(0, 0, 0), FVector(1, 1, 1)));
	Say(TEXT("signs"), V.GetSignVector());
	Say(TEXT("over"), V.Reciprocal());
	Say(TEXT("one long"), V.GetUnsafeNormal());
	Say(TEXT("so long"), V.GetClampedToSize2D(1, 2));
	Say(TEXT("off it"), V.MirrorByVector(FVector(0, 0, 1)));
	Say(TEXT("flattened"), V.Projection());
	Say(TEXT("heading"), V.HeadingAngle());
	Say(TEXT("alike"), V.CosineAngle2D(FVector(1, 1, 5)));
	Say(TEXT("sphere"), V.GetSafeNormal().UnitCartesianToSpherical());
	Say(TEXT("even"), FVector(2, 2, 2).AllComponentsEqual());
	Say(TEXT("uneven"), V.IsUniform());
	Say(TEXT("unit"), FVector(0, 1, 0).IsUnit());
	Say(TEXT("in radians"), FVector::DegreesToRadians(FVector(180, 90, 0)));
	Say(TEXT("in degrees"), FVector::RadiansToDegrees(FVector(1, 2, 0)));
	Say(TEXT("between"), FVector::SlerpNormals(FVector(1, 0, 0), FVector(0, 1, 0), 0.5f));
	Say(TEXT("toward"), FVector::SlerpVectorToDirection(FVector(4, 0, 0), FVector(0, 1, 0), 0.25f));
	Say(TEXT("bounced"), FMath::GetReflectionVector(V, FVector(0, 1, 0)));
	Say(TEXT("closest"), FMath::ClosestPointOnSegment(V, FVector(0), FVector(10, 0, 0)));
	Say(TEXT("four"), FVector4(3, 0, 4, 9).SizeSquared3());
	Say(TEXT("a unit of three"), FVector4(0, 0, 1, 9).IsUnit3());
}

void AAbacus::Pairs()
{
	const FVector2D P(3, -4);
	Said.Add(FString::Printf(TEXT("%.0f %.0f %.0f"), P.GetMin(), P.GetMax(), P.GetAbsMax()));
	Say(TEXT("signs"), P.GetSignVector());
	Say(TEXT("clamped"), P.ClampAxes(-1, 2));
	Say(TEXT("rounded"), FVector2D(2.5f, -2.4f).RoundToVector());
	Say(TEXT("from a sphere"), FVector2D(1, 2).SphericalToUnitCartesian());
	FVector2D Way;
	double Long = 0;
	K::ToDirectionAndLength2D(P, Way, Long);
	Say(TEXT("way"), Way);
	Say(TEXT("long"), Long);
}

void AAbacus::Quats()
{
	const FQuat Turn = FRotator(10, 200, 30).Quaternion(), Other = FRotator(0, 20, 0).Quaternion();
	Say(TEXT("shortest"), Turn.GetShortestArcWith(Other));
	Say(TEXT("shortest back"), (Turn * -1.0f).GetShortestArcWith(Turn));
	Say(TEXT("log"), Other.Log());
	Say(TEXT("and back"), Other.Log().Exp());
	Say(TEXT("as a vector"), Other.ToRotationVector());
	Say(TEXT("of a vector"), FQuat::MakeFromRotationVector(FVector(0, 0, 1)));
	Said.Add(FQuat(0.5f, -0.5f, 0.5f, 0.5f).ToString());
}

// What has no answer, or takes what isn't of length 1
void AAbacus::Edges()
{
	const FVector Long(4, 5, 6), None(0);
	Say(TEXT("by 0"), K::Divide_DoubleDouble(7, 0));
	Say(TEXT("by 2"), K::Divide_DoubleDouble(7, 2));
	Say(TEXT("by one with a 0"), K::Divide_VectorVector(Long, FVector(2, 0, 1)));
	Say(TEXT("by none"), K::Divide_VectorVector(Long, FVector(2, 5, 1)));
	Say(TEXT("all by 0"), K::Divide_VectorFloat(Long, 0));
	Say(TEXT("all by 2"), K::Divide_VectorInt(Long, 2));
	Say(TEXT("onto nothing"), K::ProjectVectorOnToVector(Long, None));
	Say(TEXT("root of less than 0"), K::Sqrt(-4));
	Say(TEXT("fraction"), FMath::Fractional(-2.25f));
	Say(TEXT("frac"), FMath::Frac(-2.25f));
	Say(TEXT("acos past 1"), FMath::Acos(1.5f));
	Say(TEXT("asin past 1"), FMath::Asin(-1.5f));
	Say(TEXT("about a long axis"), FVector(1, -2, 3).RotateAngleAxis(40, Long));
	Say(TEXT("about it as long as 1"), K::RotateAngleAxis(FVector(1, -2, 3), 40, Long));
	Say(TEXT("about nothing"), FVector(1, -2, 3).RotateAngleAxis(40, None));
	Say(TEXT("between long ones"), FQuat::FindBetweenNormals(FVector(1, -2, 3), Long));
	Say(TEXT("along them"), FVector::SlerpNormals(FVector(1, -2, 3), Long, 0.5f));
	Say(TEXT("the other way"), K::NegateRotator(FRotator(10, 20, 30)));
	const FVector4 Back = FVector4(1, 2, 3, 4).Reflect3(FVector4(0, 0, 1, 2));
	Said.Add(FString::Printf(TEXT("back %.1f %.1f %.1f %.1f"), Back.X, Back.Y, Back.Z, Back.W));
	for (const FVector4& One : { FVector4(0, 3, 4, 5), FVector4(0, 0, 0, 5) })
	{
		const FVector4 Way = One.GetSafeNormal();
		Said.Add(FString::Printf(TEXT("its way %.1f %.1f %.1f %.1f"), Way.X, Way.Y, Way.Z, Way.W));
	}
	Said.Add(FVector4(0, 0, 2, 5).GetUnsafeNormal3().ToString());
	const FQuat Turn = FRotator(10, 200, 30).Quaternion();
	Say(TEXT("in degrees"), K::Quat_ToRotationVector(Turn));
	Say(TEXT("of degrees"), K::Quat_MakeFromRotationVector(FVector(10, 20, 30)));
	Say(TEXT("past the second"), K::TLerp(FTransform(FRotator(0, 10, 0), Long), FTransform(FRotator(0, 50, 0), None), 1.5f));
}
