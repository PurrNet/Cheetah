#include "Gantry.h"
#include "Kismet/KismetMathLibrary.h"

const FTransform AGantry::Hook(FRotator(0, 0, 45), FVector(0, 0, -20));

static const FTransform Tilted(FRotator(30, 45, 10), FVector(10, 20, 30), FVector(1, 2, 0.5f));

void AGantry::Work()
{
	Kept();
	Asked();
	Joined();
	Turned();
	Library();
	Matrices();
}

// Kept in fields, lists, structs and locals, given to functions and changed
void AGantry::Kept()
{
	Say(TEXT("home"), Home);
	Say(TEXT("plain"), Plain);
	Say(TEXT("hook"), Hook);
	Plain = Home;
	Plain.SetLocation(FVector(1, 2, 3));
	Move(Plain, FVector(10, 0, 0));
	Say(TEXT("moved"), Plain);
	Plain.SetRotation(FQuat(FVector(0, 0, 1), UE_PI));
	Plain.SetScale3D(FVector(1, 2, 3));
	Plain.MultiplyScale3D(FVector(2, 2, 2));
	Plain.ScaleTranslation(0.5f);
	Plain.ScaleTranslation(FVector(1, 2, 1));
	Plain.ConcatenateRotation(FQuat(FVector(0, 0, 1), UE_HALF_PI));
	Say(TEXT("changed"), Plain);
	Plain.CopyTranslation(Home);
	Plain.CopyRotation(Home);
	Plain.RemoveScaling();
	Say(TEXT("copied"), Plain);
	Plain.SetComponents(FQuat::Identity, FVector(4, 5, 6), FVector(7, 8, 9));
	Say(TEXT("set"), Plain);
	Plain.SetTranslationAndScale3D(FVector(1, 1, 1), FVector(2, 2, 2));
	Say(TEXT("set again"), Plain);
	Plain.SetIdentity();
	Say(TEXT("none"), Plain.Equals(FTransform::Identity));

	for (int32 i = 0; i < 3; i++) Stops.Add(FTransform(FRotator(0, i * 90, 0), FVector(i, 0, 0)));
	Stops[1].SetScale3D(FVector(3));
	Stops[2] = Stops[2] * Stops[1];
	for (const FTransform& Stop : Stops) Say(TEXT("stop"), Stop);
	Last.Where = Stops[2];
	Last.Where.SetLocation(FVector(9, 9, 9));
	Say(TEXT("last"), Last.Where);
	FTransform Here{FVector(1, 2, 3)};
	Here = FTransform(FQuat(FVector(1, 0, 0), UE_HALF_PI));
	Say(TEXT("here"), Here);
	Say(TEXT("rotator"), FTransform(FRotator(10, 20, 30)).Rotator());
}

void AGantry::Asked()
{
	const FVector At(1, 2, 3);
	Say(TEXT("position"), Tilted.TransformPosition(At));
	Say(TEXT("position, no scale"), Tilted.TransformPositionNoScale(At));
	Say(TEXT("vector"), Tilted.TransformVector(At));
	Say(TEXT("vector, no scale"), Tilted.TransformVectorNoScale(At));
	Say(TEXT("rotation"), Tilted.TransformRotation(FQuat(FVector(0, 1, 0), 0.5f)));
	Say(TEXT("back"), Tilted.InverseTransformPosition(At));
	Say(TEXT("back, no scale"), Tilted.InverseTransformPositionNoScale(At));
	Say(TEXT("vector back"), Tilted.InverseTransformVector(At));
	Say(TEXT("vector back, no scale"), Tilted.InverseTransformVectorNoScale(At));
	Say(TEXT("rotation back"), Tilted.InverseTransformRotation(FQuat(FVector(0, 1, 0), 0.5f)));
	Say(TEXT("x"), Tilted.GetUnitAxis(EAxis::X));
	Say(TEXT("y"), Tilted.GetScaledAxis(EAxis::Y));
	Say(TEXT("widest"), Tilted.GetMaximumAxisScale());
	Say(TEXT("narrowest"), Tilted.GetMinimumAxisScale());
	Say(TEXT("larger"), Tilted.GetScaled(3));
	Say(TEXT("larger by each"), Tilted.GetScaled(FVector(1, 2, 3)));
	Say(TEXT("determinant"), Tilted.GetDeterminant());
	Say(TEXT("flat"), FTransform(FQuat::Identity, FVector(0), FVector(1, 0, 1)).InverseTransformPosition(At)); // Nothing divides by 0
}

void AGantry::Joined()
{
	const FTransform Both = Tilted * Home;
	Say(TEXT("both"), Both);
	Say(TEXT("between"), Both.GetRelativeTransform(Home));
	Say(TEXT("the same"), Both.GetRelativeTransform(Home).Equals(Tilted, 0.01f));
	Say(TEXT("inverse"), Home.Inverse());
	Say(TEXT("undone"), (Home * Home.Inverse()).Equals(FTransform::Identity, 0.001f));
	FTransform Twice = Home;
	Twice *= Home;
	Say(TEXT("twice"), Twice);
	const FTransform Mirror(FRotator(0, 30, 0), FVector(5, 0, 0), FVector(-1, 1, 1));
	Say(TEXT("mirrored"), Tilted * Mirror);
	Say(TEXT("mirrored between"), Home.GetRelativeTransform(Mirror));
	FTransform Way;
	Way.Blend(FTransform::Identity, Home, 0.25f);
	Say(TEXT("a quarter"), Way);
	Way.BlendWith(Home, 1);
	Say(TEXT("all"), Way.Equals(Home));
	Say(TEXT("placed as"), Way.TranslationEquals(Home));
	Say(TEXT("sized as"), Way.Scale3DEquals(Tilted));
	Say(TEXT("turned as"), Way.RotationEquals(FTransform(FQuat(FVector(0, 0, -1), UE_PI * 1.5f))));
	Said.Add(FTransform(FVector(1, 2, 3)).ToString());
	Said.Add(FTransform(FVector(1, 2, 3)).ToHumanReadableString().Replace(TEXT("\r\n"), TEXT("; ")));
}

void AGantry::Turned()
{
	const FQuat Tilt = FRotator(30, 45, 10).Quaternion(), Up = FQuat(FVector(0, 0, 1), UE_HALF_PI);
	Say(TEXT("axis x"), Tilt.GetAxisX());
	Say(TEXT("axis y"), Tilt.GetAxisY());
	Say(TEXT("axis z"), Tilt.GetAxisZ());
	Say(TEXT("angle"), Tilt.GetAngle());
	Say(TEXT("around"), Tilt.GetRotationAxis());
	Say(TEXT("around nothing"), FQuat::Identity.GetRotationAxis());
	Say(TEXT("apart"), Tilt.AngularDistance(Up));
	Say(TEXT("euler"), Tilt.Euler());
	Say(TEXT("of euler"), FQuat::MakeFromEuler(FVector(10, 20, 30)));
	Say(TEXT("euler of a rotator"), FRotator(1, 2, 3).Euler());
	Say(TEXT("rotator of euler"), FRotator::MakeFromEuler(FVector(1, 2, 3)));
	Say(TEXT("between"), FQuat::FindBetween(FVector(1, 0, 0), FVector(0, 1, 1)));
	Say(TEXT("between opposite"), FQuat::FindBetweenVectors(FVector(1, 0, 0), FVector(-2, 0, 0)));
	Say(TEXT("between opposite ups"), FQuat::FindBetweenNormals(FVector(0, 0, 1), FVector(0, 0, -1)));
	Say(TEXT("fast"), FQuat::FastLerp(Tilt, Up, 0.25f).GetNormalized());
	Say(TEXT("same"), Up.Equals(FQuat(FVector(0, 0, -1), UE_PI * 1.5f)));
	Say(TEXT("not same"), Up.Equals(Tilt));
	Say(TEXT("identity"), FQuat::Identity.IsIdentity());
	Say(TEXT("normalized"), FQuat(1, 1, 0, 0).IsNormalized());
	FQuat Long(1, 1, 0, 0);
	Long.Normalize();
	Say(TEXT("made so"), Long);
	Say(TEXT("unturned"), Tilt.UnrotateVector(FVector(1, 2, 3)));
	Say(TEXT("summed"), ((Tilt + Up * 2.0f) - FQuat::Identity) / 2.0f);
	Say(TEXT("dot"), Tilt | Up);
	Say(TEXT("part"), Tilt.X + Tilt.W);
	FVector Way(3, 0, 4);
	if (Way.Normalize()) Say(TEXT("way"), Way);
	FVector None(0, 0, 0);
	Say(TEXT("no way"), None.Normalize());
	FRotator Over(0, 270, -190);
	Over.Normalize();
	Say(TEXT("over"), Over);
	Say(TEXT("least"), FVector(-3, 2, 1).GetMin());
	Say(TEXT("most"), FVector(-3, 2, 1).GetMax());
	Say(TEXT("least of size"), FVector(-3, 2, 1).GetAbsMin());
	Say(TEXT("most of size"), FVector(-3, 2, 1).GetAbsMax());
	Say(TEXT("each least"), FVector(-3, 2, 1).ComponentMin(FVector(0, 0, 0)));
	Say(TEXT("each most"), FVector(-3, 2, 1).ComponentMax(FVector(0, 0, 0)));
}

// What Blueprint's nodes are
void AGantry::Library()
{
	using K = UKismetMathLibrary;
	const FTransform Made = K::MakeTransform(FVector(1, 2, 3), FRotator(10, 20, 30), FVector(2, 2, 2));
	Say(TEXT("made"), Made);
	Say(TEXT("location"), K::TransformLocation(Made, FVector(1, 0, 0)));
	Say(TEXT("direction"), K::TransformDirection(Made, FVector(1, 0, 0)));
	Say(TEXT("rotation"), K::TransformRotation(Made, FRotator(0, 90, 0)));
	Say(TEXT("location back"), K::InverseTransformLocation(Made, FVector(1, 0, 0)));
	Say(TEXT("direction back"), K::InverseTransformDirection(Made, FVector(1, 0, 0)));
	Say(TEXT("rotation back"), K::InverseTransformRotation(Made, FRotator(0, 90, 0)));
	Say(TEXT("composed"), K::ComposeTransforms(Made, Home));
	Say(TEXT("relative"), K::MakeRelativeTransform(Made, Home));
	Say(TEXT("inverted"), K::InvertTransform(Made));
	Say(TEXT("near"), K::NearlyEqual_TransformTransform(Made, Made));
	Say(TEXT("halfway"), K::TLerp(Home, Made, 0.5f));
	Say(TEXT("halfway by angles"), K::TLerp(Home, Made, 0.5f, ELerpInterpolationMode::EulerInterp));
	Say(TEXT("halfway as a screw"), K::TLerp(Home, Made, 0.3f, ELerpInterpolationMode::DualQuatInterp));
	Say(TEXT("toward"), K::TInterpTo(Home, Made, 0.1f, 2));
	Say(TEXT("at once"), K::TInterpTo(Home, Made, 0.1f, 0));
	Say(TEXT("looks"), K::FindLookAtRotation(FVector(1, 1, 0), FVector(4, 5, 5)));
	Say(TEXT("less"), K::NormalizedDeltaRotator(FRotator(0, 170, 0), FRotator(0, -170, 0)));
	Say(TEXT("turned twice"), K::ComposeRotators(FRotator(10, 0, 0), FRotator(0, 90, 0)));
	Say(TEXT("shortest"), K::RLerp(FRotator(0, 170, 0), FRotator(0, -170, 0), 0.25f, true));
	Say(TEXT("longest"), K::RLerp(FRotator(0, 170, 0), FRotator(0, -170, 0), 0.25f, false));
	Say(TEXT("forward"), K::GetForwardVector(FRotator(10, 20, 30)));
	Say(TEXT("right"), K::GetRightVector(FRotator(10, 20, 30)));
	Say(TEXT("up"), K::GetUpVector(FRotator(10, 20, 30)));
	Say(TEXT("the way"), K::GetDirectionUnitVector(FVector(1, 0, 0), FVector(1, 3, 4)));
}

void AGantry::Matrices()
{
	using K = UKismetMathLibrary;
	const FRotator Look(20, 30, 0);
	const FRotationMatrix Turned(FRotator(0, Look.Yaw, 0)); // As Unreal's own templates have a character's way
	Say(TEXT("ahead"), Turned.GetUnitAxis(EAxis::X));
	Say(TEXT("aside"), FRotationMatrix(Look).GetUnitAxis(EAxis::Y));
	Say(TEXT("above"), FRotationMatrix(Look).GetScaledAxis(EAxis::Z));
	Say(TEXT("as a rotator"), FRotationMatrix(FRotator(10, 20, 30)).Rotator());
	Say(TEXT("as a quat"), FRotationMatrix(FRotator(10, 20, 30)).ToQuat());
	Say(TEXT("of a quat"), FQuat(FRotationMatrix::MakeFromXZ(FVector(1, 1, 0), FVector(0, 0, 1))));
	const FMatrix Scaled = Tilted.ToMatrixWithScale();
	Say(TEXT("point"), FVector(Scaled.TransformPosition(FVector(1, 2, 3))));
	Say(TEXT("way"), FVector(Tilted.ToMatrixNoScale().TransformVector(FVector(1, 2, 3))));
	Say(TEXT("size"), Scaled.GetScaleVector());
	Say(TEXT("as a transform"), FTransform(Scaled));
	Say(TEXT("mirrored"), FTransform(FTransform(FRotator(0, 30, 0), FVector(5, 0, 0), FVector(1, -1, 1)).ToMatrixWithScale()));
	Say(TEXT("origin"), (Scaled * Home.ToMatrixWithScale()).GetOrigin());
	const FVector A(1, 2, 3), B(-2, 1, 0.5f), Up(0, 0, 5);
	const FRotator All[] = { K::MakeRotFromX(A), K::MakeRotFromY(A), K::MakeRotFromZ(A), K::MakeRotFromXY(A, B), K::MakeRotFromXZ(A, B), K::MakeRotFromYX(A, B), K::MakeRotFromYZ(A, B),
		K::MakeRotFromZX(A, B), K::MakeRotFromZY(A, B), K::MakeRotFromX(Up), K::MakeRotFromXZ(Up, Up * 2), K::MakeRotationFromAxes(FVector(0, 2, 0), FVector(-1, 0, 0), FVector(0, 0, 3)),
		K::RotatorFromAxisAndAngle(FVector(0, 1, 1), 40), K::FindRelativeLookAtRotation(Home, A) };
	for (const FRotator& One : All) Say(TEXT("made of axes"), One);
}
