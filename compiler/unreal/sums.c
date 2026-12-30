#include "sums.h"

#include <string.h>

static const unreal_sum sums[] = {
    // The numbers Unreal has a name for, UE_PI and PI
    {"#", "PI", "", NULL, 'f', "3.1415927"},
    {"#", "HALF_PI", "", NULL, 'f', "1.5707964"},
    {"#", "TWO_PI", "", NULL, 'f', "6.2831855"},
    {"#", "INV_PI", "", NULL, 'f', "0.31830987"},
    {"#", "PI_SQUARED", "", NULL, 'f', "9.869605"},
    {"#", "SMALL_NUMBER", "", NULL, 'f', "0.00000001"},
    {"#", "KINDA_SMALL_NUMBER", "", NULL, 'f', "0.0001"},
    {"#", "BIG_NUMBER", "", NULL, 'f', "3.4e38"},
    {"#", "EULERS_NUMBER", "", NULL, 'f', "2.7182817"},
    {"#", "GOLDEN_RATIO", "", NULL, 'f', "1.618034"},
    {"#", "SQRT_2", "", NULL, 'f', "1.4142135"},
    {"#", "SQRT_3", "", NULL, 'f', "1.7320508"},
    {"#", "INV_SQRT_2", "", NULL, 'f', "0.70710677"},
    {"#", "INV_SQRT_3", "", NULL, 'f', "0.57735026"},
    {"#", "DELTA", "", NULL, 'f', "0.00001"},
    {"#", "MAX_FLT", "", NULL, 'f', "3.4028235e38"},
    {"#", "MAX_flt", "", NULL, 'f', "3.4028235e38"},
    {"#", "FLT_MAX", "", NULL, 'f', "3.4028235e38"},
    {"#", "MIN_flt", "", NULL, 'f', "1.17549435e-38"},
    {"#", "FLT_MIN", "", NULL, 'f', "1.17549435e-38"},
    {"#", "LOWEST_flt", "", NULL, 'f', "-3.4028235e38"},
    {"#", "DOUBLE_PI", "", NULL, 'd', "3.141592653589793d"},
    {"#", "DOUBLE_HALF_PI", "", NULL, 'd', "1.5707963267948966d"},
    {"#", "DOUBLE_TWO_PI", "", NULL, 'd', "6.283185307179586d"},
    {"#", "DOUBLE_SMALL_NUMBER", "", NULL, 'd', "0.00000001d"},
    {"#", "DOUBLE_KINDA_SMALL_NUMBER", "", NULL, 'd', "0.0001d"},
    {"#", "DOUBLE_BIG_NUMBER", "", NULL, 'd', "3.4e38d"},
    {"#", "MAX_dbl", "", NULL, 'd', "1.7976931348623157e308d"},
    {"#", "DBL_MAX", "", NULL, 'd', "1.7976931348623157e308d"},
    {"#", "MIN_dbl", "", NULL, 'd', "2.2250738585072014e-308d"},
    {"#", "LOWEST_dbl", "", NULL, 'd', "-1.7976931348623157e308d"},
    {"#", "MAX_int32", "", NULL, 'i', "2147483647"},
    {"#", "MIN_int32", "", NULL, 'i', "0x80000000"}, // (`-2147483648` is the long 2147483648 made negative)
    {"#", "LOWEST_int32", "", NULL, 'i', "0x80000000"},
    {"#", "MAX_int8", "", NULL, 'i', "127"},
    {"#", "MAX_int16", "", NULL, 'i', "32767"},
    {"#", "MAX_uint16", "", NULL, 'i', "65535"},
    {"#", "MAX_int64", "", NULL, 'l', "9223372036854775807"},
    {"#", "MIN_int64", "", NULL, 'l', "(-9223372036854775807 - 1)"},
    {"#", "LOWEST_int64", "", NULL, 'l', "(-9223372036854775807 - 1)"},
    {"#", "MAX_uint32", "", NULL, 'l', "4294967295"},
    {"#", "MAX_uint8", "", NULL, 'i', "255"},
    {"#", "MIN_uint8", "", NULL, 'i', "0"},
    {"#", "LOWEST_uint8", "", NULL, 'i', "0"},
    {"FMath", "FloorToInt", "e", NULL, 'j', "int(Math.Floor($0))"},
    {"FMath", "FloorToInt32", "e", NULL, 'i', "int(Math.Floor($0))"},
    {"FMath", "CeilToInt", "e", NULL, 'j', "int(Math.Ceil($0))"},
    {"FMath", "CeilToInt32", "e", NULL, 'i', "int(Math.Ceil($0))"},
    {"FMath", "RoundToInt", "e", NULL, 'j', "int(UnrealRound($0))"},
    {"FMath", "RoundToInt32", "e", NULL, 'i', "int(UnrealRound($0))"},
    {"FMath", "RoundToFloat", "e", NULL, 'e', "UnrealRound($0)"},
    {"FMath", "TruncToInt", "e", NULL, 'j', "int($0)"},
    {"FMath", "TruncToInt32", "e", NULL, 'i', "int($0)"},
    {"FMath", "TruncToFloat", "e", NULL, 'e', "Math.Trunc($0)"},
    {"FMath", "Frac", "e", NULL, 'e', "Math.Frac($0)"},
    {"FMath", "Fractional", "e", NULL, 'e', "UnrealFractional($0)"},
    {"FMath", "Acos", "e", NULL, 'e', "UnrealAcos($0)"},
    {"FMath", "Asin", "e", NULL, 'e', "UnrealAsin($0)"},
    {"FMath", "Fmod", "ee", NULL, 'e', "UnrealFmod($0, $1)"},
    {"FMath", "Sign", "n", NULL, 'n', "Math.Sign($0)"},
    {"FMath", "Max3", "nnn", NULL, 'n', "Math.Max(Math.Max($0, $1), $2)"},
    {"FMath", "Min3", "nnn", NULL, 'n', "Math.Min(Math.Min($0, $1), $2)"},
    {"FMath", "InvSqrt", "f", NULL, 'f', "(1.0 / Math.Sqrt($0))"},
    {"FMath", "Wrap", "fff", NULL, 'f', "UnrealWrap($0, $1, $2)"},
    {"FMath", "GridSnap", "ff", NULL, 'f', "UnrealGridSnap($0, $1)"},
    {"FMath", "IsNearlyEqual", "ee,e", "0.00000001", 'b', "UnrealIsNearlyEqual($0, $1, $2)"},
    {"FMath", "UnwindDegrees", "f", NULL, 'f', "UnrealUnwindDegrees($0)"},
    {"FMath", "FindDeltaAngleDegrees", "ff", NULL, 'f', "UnrealFindDeltaAngleDegrees($0, $1)"},
    {"FMath", "ClampAngle", "fff", NULL, 'f', "UnrealClampAngle($0, $1, $2)"},
    {"FMath", "SmoothStep", "fff", NULL, 'f', "UnrealSmoothStep($0, $1, $2)"},
    {"FMath", "GetRangePct", "fff", NULL, 'f', "UnrealGetRangePct($0, $1, $2)"},
    {"FMath", "GetMappedRangeValueClamped", "wwf", NULL, 'f', "UnrealMapRangeClamped($0, $1, $2)"},
    {"FMath", "GetMappedRangeValueUnclamped", "wwf", NULL, 'f', "UnrealMapRange($0, $1, $2)"},
    {"FMath", "InterpEaseIn", "ttff", NULL, 't', "Math.Lerp($0, $1, Math.Pow($2, $3))"},
    {"FMath", "InterpEaseOut", "ttff", NULL, 't', "Math.Lerp($0, $1, UnrealEaseOut($2, $3))"},
    {"FMath", "InterpEaseInOut", "ttff", NULL, 't', "Math.Lerp($0, $1, UnrealEaseInOut($2, $3))"},
    {"FMath", "InterpStep", "ttfi", NULL, 't', "Math.Lerp($0, $1, UnrealStepped($2, $3))"},
    {"FMath", "InterpSinIn", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealSinIn($2))"},
    {"FMath", "InterpSinOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealSinOut($2))"},
    {"FMath", "InterpSinInOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealSinInOut($2))"},
    {"FMath", "InterpExpoIn", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealExpoIn($2))"},
    {"FMath", "InterpExpoOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealExpoOut($2))"},
    {"FMath", "InterpExpoInOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealExpoInOut($2))"},
    {"FMath", "InterpCircularIn", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealCircularIn($2))"},
    {"FMath", "InterpCircularOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealCircularOut($2))"},
    {"FMath", "InterpCircularInOut", "ttf", NULL, 't', "Math.Lerp($0, $1, UnrealCircularInOut($2))"},
    {"FMath", "LogX", "ff", NULL, 'f', "(Math.Log($1) / Math.Log($0))"},
    {"FMath", "Log2", "f", NULL, 'f', "(Math.Log($0) * 1.442695)"},
    {"FMath", "MakePulsatingValue", "ff,f", "0.0", 'f', "(0.5 + 0.5 * Math.Sin((0.25 + $2) * 6.2831855 + $0 * 6.2831855 * $1))"},
    {"FMath", "FixedTurn", "fff", NULL, 'f', "UnrealFixedTurn($0, $1, $2)"},
    {"FMath", "GetReflectionVector", "vv", NULL, 'v', "UnrealReflected($0, $1)"},
    {"FMath", "ClosestPointOnSegment", "vvv", NULL, 'v', "UnrealOnSegment($0, $1, $2)"},
    {"FMath", "PointDistToSegment", "vvv", NULL, 'f', "Math.Distance($0, UnrealOnSegment($0, $1, $2))"},
    {"FMath", "PointDistToLine", "vvv", NULL, 'f', "Math.Distance($0, UnrealOnLine($0, $2, $1))"},
    {"FMath", "WeightedMovingAverage", "fff", NULL, 'f', "Math.Lerp($1, $0, Math.Saturate($2))"},
    {"FMath", "DynamicWeightedMovingAverage", "fffff", NULL, 'f', "UnrealMovingAverage($0, $1, $2, $3, $4)"},
    {"FMath", "FInterpTo", "ffff", NULL, 'f', "UnrealFInterpTo($0, $1, $2, $3)"},
    {"FMath", "FInterpConstantTo", "ffff", NULL, 'f', "UnrealFInterpConstantTo($0, $1, $2, $3)"},
    {"FMath", "VInterpTo", "vvff", NULL, 'v', "UnrealVInterpTo($0, $1, $2, $3)"},
    {"FMath", "VInterpConstantTo", "vvff", NULL, 'v', "UnrealVInterpConstantTo($0, $1, $2, $3)"},
    {"FMath", "Vector2DInterpTo", "wwff", NULL, 'w', "UnrealVInterpTo($0, $1, $2, $3)"},
    {"FMath", "Vector2DInterpConstantTo", "wwff", NULL, 'w', "UnrealVInterpConstantTo($0, $1, $2, $3)"},
    {"FMath", "RInterpTo", "rrff", NULL, 'r', "UnrealRInterpTo($0, $1, $2, $3)"},
    {"FMath", "RInterpConstantTo", "rrff", NULL, 'r', "UnrealRInterpConstantTo($0, $1, $2, $3)"},
    {"FVector::", "Dist2D", "vv", NULL, 'f', "UnrealDist2D($0, $1)"},
    {"FVector::", "DistXY", "vv", NULL, 'f', "UnrealDist2D($0, $1)"},
    {"FVector::", "DistSquared2D", "vv", NULL, 'f', "UnrealDistSquared2D($0, $1)"},
    {"FVector::", "DistSquaredXY", "vv", NULL, 'f', "UnrealDistSquared2D($0, $1)"},
    {"FVector::", "VectorPlaneProject", "vv", NULL, 'v', "UnrealPlaneProject($0, $1)"},
    {"FVector2D::", "CrossProduct", "ww", NULL, 'f', "UnrealCross2D($0, $1)"},
    {"FVector::", "SlerpNormals", "vvf", NULL, 'v', "UnrealSlerpedNormals($0, $1, $2)"},
    {"FVector::", "SlerpVectorToDirection", "vvf", NULL, 'v', "UnrealSlerped($0, $1, $2)"},
    {"FVector::", "DegreesToRadians", "v", NULL, 'v', "($0 * 0.017453292)"},
    {"FVector::", "RadiansToDegrees", "v", NULL, 'v', "($0 * 57.29578)"},
    {"FVector.", "GetClampedToMaxSize", "f", NULL, 'v', "UnrealClampedToMaxSize($s, $0)"},
    {"FVector.", "GetClampedToMaxSize2D", "f", NULL, 'v', "UnrealClampedToMaxSize2D($s, $0)"},
    {"FVector.", "GetClampedToSize", "ff", NULL, 'v', "UnrealClampedToSize($s, $0, $1)"},
    {"FVector.", "ProjectOnTo", "v", NULL, 'v', "UnrealProjectOnTo($s, $0)"},
    {"FVector.", "ProjectOnToNormal", "v", NULL, 'v', "UnrealProjectOnToNormal($s, $0)"},
    {"FVector.", "RotateAngleAxis", "fv", NULL, 'v', "UnrealTurnedAbout($s, Math.Radians($0), $1)"},
    {"FVector.", "GetAbs", "", NULL, 'v', "Math.Abs($s)"},
    {"FVector.", "Equals", "v,f", "0.0001", 'b', "UnrealEquals($s, $0, $1)"},
    {"FVector.", "IsNearlyZero", ",f", "0.0001", 'b', "UnrealEquals($s, float3(0, 0, 0), $0)"},
    {"FVector.", "IsNormalized", "", NULL, 'b', "(Math.Abs(1.0 - Math.LengthSq($s)) < 0.01)"},
    {"FVector.", "Rotation", "", NULL, 'r', "UnrealToward($s)"},
    {"FVector.", "ToOrientationRotator", "", NULL, 'r', "UnrealToward($s)"},
    {"FVector.", "ToOrientationQuat", "", NULL, 'q', "UnrealRotator(UnrealToward($s))"},
    {"FVector.", "GetMin", "", NULL, 'f', "UnrealLeast($s)"},
    {"FVector.", "GetMax", "", NULL, 'f', "UnrealMost($s)"},
    {"FVector.", "GetAbsMin", "", NULL, 'f', "UnrealLeast(Math.Abs($s))"},
    {"FVector.", "GetAbsMax", "", NULL, 'f', "UnrealMost(Math.Abs($s))"},
    {"FVector.", "ComponentMin", "v", NULL, 'v', "Math.Min($s, $0)"},
    {"FVector.", "ComponentMax", "v", NULL, 'v', "Math.Max($s, $0)"},
    {"FVector.", "GridSnap", "f", NULL, 'v', "UnrealSnapped($s, $0)"},
    {"FVector.", "BoundToCube", "f", NULL, 'v', "Math.Clamp($s, float3(-($0)), float3($0))"},
    {"FVector.", "BoundToBox", "vv", NULL, 'v', "Math.Clamp($s, $0, $1)"},
    {"FVector.", "GetSignVector", "", NULL, 'v', "UnrealSigns($s)"},
    {"FVector.", "Reciprocal", "", NULL, 'v', "UnrealReciprocal($s)"},
    {"FVector.", "GetUnsafeNormal", "", NULL, 'v', "(($s) / Math.Length($s))"},
    {"FVector.", "GetClampedToSize2D", "ff", NULL, 'v', "UnrealClampedToSize2D($s, $0, $1)"},
    {"FVector.", "MirrorByVector", "v", NULL, 'v', "(($s) - $0 * (2.0 * Math.Dot($s, $0)))"},
    {"FVector.", "Projection", "", NULL, 'v', "UnrealProjection($s)"},
    {"FVector.", "HeadingAngle", "", NULL, 'f', "UnrealHeading($s)"},
    {"FVector.", "CosineAngle2D", "v", NULL, 'f', "Math.Dot(Math.Normalize(($s).xy), Math.Normalize(($0).xy))"},
    {"FVector.", "UnitCartesianToSpherical", "", NULL, 'w', "UnrealSpherical($s)"},
    {"FVector.", "AllComponentsEqual", ",f", "0.0001", 'b', "UnrealUniform($s, $0)"},
    {"FVector.", "IsUniform", ",f", "0.0001", 'b', "UnrealUniform($s, $0)"},
    {"FVector.", "IsUnit", ",f", "0.0001", 'b', "(Math.Abs(1.0 - Math.LengthSq($s)) < $0)"},
    {"FQuat::", "Slerp", "qqf", NULL, 'q', "Math.Slerp($0, $1, $2)"},
    {"FQuat::", "FastLerp", "qqf", NULL, 'q', "UnrealFastLerp($0, $1, $2)"},
    {"FQuat::", "FindBetween", "vv", NULL, 'q', "UnrealBetween($0, $1)"},
    {"FQuat::", "FindBetweenVectors", "vv", NULL, 'q', "UnrealBetween($0, $1)"},
    {"FQuat::", "FindBetweenNormals", "vv", NULL, 'q', "UnrealBetweenOf($0, $1, 1.0)"},
    {"FQuat::", "MakeFromEuler", "v", NULL, 'q', "UnrealRotator(($0).yzx)"},
    {"FQuat::", "PurrAxes", "vvv", NULL, 'q', "UnrealOfAxes($0, $1, $2)"}, // transforms.inc's
    {"FQuat::", "PurrHelix", "vqvqf", NULL, 'v', "UnrealHelix($0, $1, $2, $3, $4)"},
    {"FQuat.", "UnrotateVector", "v", NULL, 'v', "Math.Rotate(Math.Inverse($s), $0)"},
    {"FQuat.", "GetAxisX", "", NULL, 'v', "Math.Rotate($s, float3(1, 0, 0))"},
    {"FQuat.", "GetAxisY", "", NULL, 'v', "Math.Rotate($s, float3(0, 1, 0))"},
    {"FQuat.", "GetAxisZ", "", NULL, 'v', "Math.Rotate($s, float3(0, 0, 1))"},
    {"FQuat.", "AngularDistance", "q", NULL, 'f', "UnrealAngularDistance($s, $0)"},
    {"FQuat.", "GetAngle", "", NULL, 'f', "(UnrealAcos(($s).value.w) * 2.0)"},
    {"FQuat.", "GetShortestArcWith", "q", NULL, 'q', "UnrealShortestArc($s, $0)"},
    {"FQuat.", "Log", "", NULL, 'q', "UnrealLogOf($s)"},
    {"FQuat.", "Exp", "", NULL, 'q', "UnrealExpOf($s)"},
    {"FQuat.", "ToRotationVector", "", NULL, 'v', "(UnrealLogOf($s).value.xyz * 2.0)"},
    {"FQuat::", "MakeFromRotationVector", "v", NULL, 'q', "UnrealExpOf(quaternion(float4($0 * 0.5, 0.0)))"},
    {"FQuat.", "ToString", "", NULL, 's', "UnrealQuatText($s)"},
    {"FQuat.", "Size", "", NULL, 'f', "Math.Length(($s).value)"},
    {"FQuat.", "SizeSquared", "", NULL, 'f', "Math.LengthSq(($s).value)"},
    {"FQuat.", "GetRotationAxis", "", NULL, 'v', "UnrealAxisOf($s)"},
    {"FQuat.", "Euler", "", NULL, 'v', "(UnrealDegrees($s)).zxy"},
    {"FQuat.", "Equals", "q,f", "0.0001", 'b', "UnrealSameQuat($s, $0, $1)"},
    {"FQuat.", "IsIdentity", ",f", "0.00000001", 'b', "UnrealSameQuat($s, quaternion.identity, $0)"},
    {"FQuat.", "IsNormalized", "", NULL, 'b', "(Math.Abs(1.0 - Math.LengthSq(($s).value)) < 0.01)"},
    {"FRotator::", "MakeFromEuler", "v", NULL, 'r', "($0).yzx"},
    {"FRotator.", "Euler", "", NULL, 'v', "($s).zxy"},
    {"FRotator::", "NormalizeAxis", "f", NULL, 'f', "UnrealNormalizeAxis($0)"},
    {"FRotator::", "ClampAxis", "f", NULL, 'f', "UnrealClampAxis($0)"},
    {"FRotator.", "GetNormalized", "", NULL, 'r', "UnrealNormalized($s)"},
    {"FRotator.", "GetDenormalized", "", NULL, 'r', "UnrealDenormalized($s)"},
    {"FRotator.", "Equals", "r,f", "0.0001", 'b', "UnrealSameTurn($s, $0, $1)"},
    {"FRotator.", "IsNearlyZero", ",f", "0.0001", 'b', "UnrealSameTurn($s, float3(0), $0)"},
    {"FRotator.", "IsZero", "", NULL, 'b', "(UnrealDenormalized($s) == float3(0))"},
    {"FVector2D.", "GetRotated", "f", NULL, 'w', "UnrealRotated($s, $0)"},
    {"FVector2D.", "GetAbs", "", NULL, 'w', "Math.Abs($s)"},
    {"FVector2D.", "GetMin", "", NULL, 'f', "Math.Min(($s).x, ($s).y)"},
    {"FVector2D.", "GetMax", "", NULL, 'f', "Math.Max(($s).x, ($s).y)"},
    {"FVector2D.", "GetAbsMax", "", NULL, 'f', "Math.Max(Math.Abs(($s).x), Math.Abs(($s).y))"},
    {"FVector2D.", "GetSignVector", "", NULL, 'w', "float2(($s).x >= 0.0 ? 1.0 : -1.0, ($s).y >= 0.0 ? 1.0 : -1.0)"},
    {"FVector2D.", "ClampAxes", "ff", NULL, 'w', "Math.Clamp($s, float2($0), float2($1))"},
    {"FVector2D.", "RoundToVector", "", NULL, 'w', "float2(UnrealRound(($s).x), UnrealRound(($s).y))"},
    {"FVector2D.", "SphericalToUnitCartesian", "", NULL, 'v', "UnrealFromSpherical($s)"},
    {"FVector2D.", "Equals", "w,f", "0.0001", 'b', "UnrealEquals($s, $0, $1)"},
    {"FVector2D.", "IsNearlyZero", ",f", "0.0001", 'b', "UnrealEquals($s, float2(0, 0), $0)"},
    {"FVector2D.", "IntPoint", "", NULL, 'p', "int2(int(UnrealRound(($s).x)), int(UnrealRound(($s).y)))"},
    {"FVector2D.", "ToString", "", NULL, 's', "UnrealText($s)"},
    {"FVector.", "ToString", "", NULL, 's', "UnrealText($s)"},
    {"FRotator.", "ToString", "", NULL, 's', "UnrealTurnText($s)"},
    {"FVector4.", "Size", "", NULL, 'f', "Math.Length($s)"},
    {"FVector4.", "SizeSquared", "", NULL, 'f', "Math.LengthSq($s)"},
    {"FVector4.", "GetSafeNormal", ",f", "0.00000001", 'x', "UnrealNormal3($s, $0)"},
    {"FVector4.", "GetUnsafeNormal3", "", NULL, 'x', "float4(($s).xyz / Math.Length(($s).xyz), 0.0)"},
    {"FVector4.", "Reflect3", "x", NULL, 'x', "UnrealReflected3($s, $0)"},
    {"FVector4.", "Size3", "", NULL, 'f', "Math.Length(($s).xyz)"},
    {"FVector4.", "SizeSquared3", "", NULL, 'f', "Math.LengthSq(($s).xyz)"},
    {"FVector4.", "IsUnit3", ",f", "0.0001", 'b', "(Math.Abs(1.0 - Math.LengthSq(($s).xyz)) < $0)"},
    {"FVector4.", "Equals", "x,f", "0.0001", 'b', "UnrealEquals($s, $0, $1)"},
    {"FVector4.", "IsNearlyZero3", ",f", "0.0001", 'b', "UnrealEquals(($s).xyz, float3(0, 0, 0), $0)"},
    {"FVector4.", "ToString", "", NULL, 's', "UnrealText($s)"},
    {"FIntPoint.", "Size", "", NULL, 'i', "UnrealSize($s)"},
    {"FIntPoint.", "SizeSquared", "", NULL, 'i', "UnrealSizeSquared($s)"},
    {"FIntPoint.", "ComponentMin", "p", NULL, 'p', "Math.Min($s, $0)"},
    {"FIntPoint.", "ComponentMax", "p", NULL, 'p', "Math.Max($s, $0)"},
    {"FIntPoint.", "GetMin", "", NULL, 'i', "UnrealLeast($s)"},
    {"FIntPoint.", "GetMax", "", NULL, 'i', "UnrealMost($s)"},
    {"FIntPoint.", "ToString", "", NULL, 's', "UnrealText($s)"},
    {"FIntVector.", "Size", "", NULL, 'i', "UnrealSize($s)"},
    {"FIntVector.", "ComponentMin", "k", NULL, 'k', "Math.Min($s, $0)"},
    {"FIntVector.", "ComponentMax", "k", NULL, 'k', "Math.Max($s, $0)"},
    {"FIntVector.", "GetMin", "", NULL, 'i', "UnrealLeast($s)"},
    {"FIntVector.", "GetMax", "", NULL, 'i', "UnrealMost($s)"},
    {"FIntVector.", "ToString", "", NULL, 's', "UnrealText($s)"},
};

// Each by its name, with what Unreal calls it above it. One of several types is several lines of one name
static const struct {
    const char *name, *code;
} functions[] = {
    {"UnrealRound", "float UnrealRound(float x) { return Math.Floor(x + 0.5); } // A half up: Math.Round takes it to the even one"},
    {"UnrealRoundOfDouble", "double UnrealRoundOfDouble(double x) { return Math.Floor(x + 0.5d); }"},
    {"UnrealFmodOfDouble", "double UnrealFmodOfDouble(double x, double y)\n{\n    double by = Math.Abs(y);\n    if (!(by > 0.00000001d) || !(Math.Abs(x) <= 1.7e308d)) return 0.0d;\n"
                           "    mut double left = Math.Abs(x);\n    mut double part = by;\n    while (part <= left * 0.5d) part *= 2.0d;\n"
                           "    for (; part >= by; part *= 0.5d)\n    {\n        if (left >= part) left -= part;\n    }\n    return x < 0.0d ? -left : left;\n}"}, // Each step of it is exact
    {"UnrealSafeNormal2D", "float2 UnrealSafeNormal2D(float2 way, float least) { return Math.LengthSq(way) > least ? Math.Normalize(way) : float2(0); }"},
    {"UnrealSafeNormal", "float3 UnrealSafeNormal(float3 way, float least) { return Math.LengthSq(way) < least && Math.LengthSq(way) != 1 ? float3(0) : Math.Normalize(way); }"}, // Unreal gives one of length 1 back, whatever the least
    {"UnrealSafeTurn", "quaternion UnrealSafeTurn(quaternion turn, float least) { return Math.LengthSq(turn.value) < least ? quaternion.identity : Math.Normalize(turn); }"},
    {"UnrealAcosOfDouble", "double UnrealAcosOfDouble(double x) { return Math.Acos(x < -1.0d ? -1.0d : x < 1.0d ? x : 1.0d); }"},
    {"UnrealAsinOfDouble", "double UnrealAsinOfDouble(double x) { return Math.Asin(x < -1.0d ? -1.0d : x < 1.0d ? x : 1.0d); }"},
    {"UnrealFractionalOfDouble", "double UnrealFractionalOfDouble(double x) { return x - Math.Trunc(x); }"},
    {"UnrealIsNearlyEqualOfDouble", "bool UnrealIsNearlyEqualOfDouble(double a, double b, double by) { return Math.Abs(a - b) <= by; }"},
    {"UnrealFloorMod", "float UnrealFloorMod(float x, float by) { return x - by * Math.Floor(x / by); }"},
    {"UnrealFmod", "float UnrealFmod(float x, float y) { return Math.Abs(y) <= 0.00000001 ? 0.0 : float(double(x) - double(y) * Math.Trunc(double(x) / double(y))); }"},
    {"UnrealWrap", "float UnrealWrap(float x, float from, float to)\n{\n    float size = to - from;\n    if (size == 0.0) return to;\n    if (x < from)\n    {\n        float left = UnrealFmod(from - x, size);\n        return left != 0.0 ? to - left : from;\n    }\n"
                   "    if (x > to)\n    {\n        float left = UnrealFmod(x - to, size);\n        return left != 0.0 ? from + left : to;\n    }\n    return x;\n}"},
    {"UnrealGridSnap", "float UnrealGridSnap(float x, float grid) { return grid == 0.0 ? x : Math.Floor((x + grid * 0.5) / grid) * grid; }"},
    {"UnrealIsNearlyEqual", "bool UnrealIsNearlyEqual(float a, float b, float by) { return Math.Abs(a - b) <= by; }"},
    {"UnrealUnwindDegrees", "float UnrealUnwindDegrees(float a) { return a >= -180.0 && a <= 180.0 ? a : a - 360.0 * Math.Round(a / 360.0); }"},
    {"UnrealClampAxis", "float UnrealClampAxis(float a)\n{\n    float left = UnrealFmod(a, 360.0);\n    return left < 0.0 ? left + 360.0 : left;\n}"},
    {"UnrealNormalizeAxis", "float UnrealNormalizeAxis(float a)\n{\n    float left = UnrealClampAxis(a);\n    return left > 180.0 ? left - 360.0 : left;\n}"},
    {"UnrealNormalized", "float3 UnrealNormalized(float3 a) { return float3(UnrealNormalizeAxis(a.x), UnrealNormalizeAxis(a.y), UnrealNormalizeAxis(a.z)); }"},
    {"UnrealDenormalized", "float3 UnrealDenormalized(float3 a) { return float3(UnrealClampAxis(a.x), UnrealClampAxis(a.y), UnrealClampAxis(a.z)); }"},
    {"UnrealSameTurn", "bool UnrealSameTurn(float3 a, float3 b, float by) { return UnrealEquals(UnrealNormalized(a - b), float3(0), by); }"},
    {"UnrealRotator", "quaternion UnrealRotator(float3 turn) // FRotator::Quaternion: its pitch, yaw and roll are x, y and z\n{\n    float3 half = turn * 0.008726646;\n    float sp = Math.Sin(half.x); float cp = Math.Cos(half.x);\n    float sy = Math.Sin(half.y); float cy = Math.Cos(half.y);\n"
                      "    float sr = Math.Sin(half.z); float cr = Math.Cos(half.z);\n    return quaternion(cr * sp * sy - sr * cp * cy, -cr * sp * cy - sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy);\n}"},
    {"UnrealFastLerp", "quaternion UnrealFastLerp(quaternion a, quaternion b, float alpha) // Not of length 1, as Unreal's\n{\n    float near = Math.Dot(a.value, b.value) >= 0.0 ? 1.0 - alpha : alpha - 1.0;\n    return quaternion(b.value * alpha + a.value * near);\n}"},
    {"UnrealHelix", "float3 UnrealHelix(float3 a, quaternion turnA, float3 b, quaternion turnB, float alpha) // Where an FDualQuat between the two is\n{\n    float near = Math.Dot(turnA.value, turnB.value) < 0.0 ? -alpha : alpha;\n    quaternion half = Math.Mul(quaternion(a.x * 0.5, a.y * 0.5, a.z * 0.5, 0.0), turnA); quaternion other = Math.Mul(quaternion(b.x * 0.5, b.y * 0.5, b.z * 0.5, 0.0), turnB);\n    float4 r = turnA.value * (1.0 - alpha) + turnB.value * near;\n    quaternion moved = Math.Mul(quaternion(half.value * (1.0 - alpha) + other.value * near), quaternion(-r.x, -r.y, -r.z, r.w));\n    return moved.value.xyz * (2.0 / Math.LengthSq(r));\n}"},
    {"UnrealSameQuat", "bool UnrealSameQuat(quaternion a, quaternion b, float by) // The two that are one turn\n{\n    float4 less = Math.Abs(a.value - b.value); float4 more = Math.Abs(a.value + b.value);\n"
                       "    return Math.Max(Math.Max(less.x, less.y), Math.Max(less.z, less.w)) <= by || Math.Max(Math.Max(more.x, more.y), Math.Max(more.z, more.w)) <= by;\n}"},
    {"UnrealAngularDistance", "float UnrealAngularDistance(quaternion a, quaternion b)\n{\n    float both = Math.Dot(a.value, b.value);\n    return UnrealAcos(2.0 * both * both - 1.0);\n}"},
    {"UnrealAxisOf", "float3 UnrealAxisOf(quaternion turn)\n{\n    float s = Math.Sqrt(Math.Max(1.0 - turn.value.w * turn.value.w, 0.0));\n    return s >= 0.0001 ? turn.value.xyz / s : float3(1, 0, 0);\n}"},
    {"UnrealBetween", "quaternion UnrealBetween(float3 a, float3 b) { return UnrealBetweenOf(a, b, Math.Sqrt(Math.LengthSq(a) * Math.LengthSq(b))); }"},
    {"UnrealBetweenOf", "quaternion UnrealBetweenOf(float3 a, float3 b, float long) // `long`: their lengths multiplied\n{\n    float w = long + Math.Dot(a, b);\n"
                      "    if (w >= 0.000001 * long) return UnrealSafeTurn(quaternion(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x, w), 0.00000001);\n"
                      "    return UnrealSafeTurn(Math.Abs(a.x) > Math.Abs(a.y) && Math.Abs(a.x) > Math.Abs(a.z) ? quaternion(-a.z, 0.0, a.x, 0.0) : quaternion(0.0, -a.z, a.y, 0.0), 0.00000001); // They point away from each other\n}"},
    {"UnrealOfAxes", "quaternion UnrealOfAxes(float3 x, float3 y, float3 z) // FQuat(FMatrix), by where its axes go\n{\n    float all = x.x + y.y + z.z;\n"
                     "    if (all > 0.0)\n    {\n        float w = Math.Sqrt(all + 1.0); float s = 0.5 / w;\n        return Math.Normalize(quaternion((y.z - z.y) * s, (z.x - x.z) * s, (x.y - y.x) * s, 0.5 * w));\n    }\n"
                     "    if (x.x >= y.y && x.x >= z.z)\n    {\n        float r = Math.Sqrt(x.x - y.y - z.z + 1.0); float s = 0.5 / r;\n        return Math.Normalize(quaternion(0.5 * r, (x.y + y.x) * s, (x.z + z.x) * s, (y.z - z.y) * s));\n    }\n"
                     "    if (y.y >= z.z)\n    {\n        float r = Math.Sqrt(y.y - z.z - x.x + 1.0); float s = 0.5 / r;\n        return Math.Normalize(quaternion((y.x + x.y) * s, 0.5 * r, (y.z + z.y) * s, (z.x - x.z) * s));\n    }\n"
                     "    float r = Math.Sqrt(z.z - x.x - y.y + 1.0); float s = 0.5 / r;\n    return Math.Normalize(quaternion((z.x + x.z) * s, (z.y + y.z) * s, 0.5 * r, (x.y - y.x) * s));\n}"},
    {"UnrealRLerp", "float3 UnrealRLerp(float3 a, float3 b, float t) { return a + UnrealNormalized(b - a) * t; }"},
    {"UnrealFindDeltaAngleDegrees", "float UnrealFindDeltaAngleDegrees(float a, float b) { return UnrealWrap(b - a, -180.0, 180.0); }"},
    {"UnrealClampAngle", "float UnrealClampAngle(float a, float from, float to)\n{\n    float most = UnrealFloorMod(to - from, 360.0) * 0.5;\n    float middle = UnrealFloorMod(from + most, 360.0);\n    float off = UnrealUnwindDegrees(a - middle);\n"
                         "    return UnrealUnwindDegrees(off > most ? middle + most : off < -most ? middle - most : a);\n}"},
    {"UnrealSmoothStep", "float UnrealSmoothStep(float a, float b, float x)\n{\n    if (x < a) return 0.0;\n    if (x >= b) return 1.0;\n    float t = (x - a) / (b - a);\n    return t * t * (3.0 - 2.0 * t);\n}"},
    {"UnrealGetRangePct", "float UnrealGetRangePct(float from, float to, float x)\n{\n    float size = to - from;\n    if (Math.Abs(size) <= 0.00000001) return x >= to ? 1.0 : 0.0;\n    return (x - from) / size;\n}"},
    {"UnrealMapRange", "float UnrealMapRange(float2 from, float2 to, float x) { return Math.Lerp(to.x, to.y, UnrealGetRangePct(from.x, from.y, x)); }"},
    {"UnrealMapRangeClamped", "float UnrealMapRangeClamped(float2 from, float2 to, float x) { return Math.Lerp(to.x, to.y, Math.Saturate(UnrealGetRangePct(from.x, from.y, x))); }"},
    {"UnrealEaseOut", "float UnrealEaseOut(float alpha, float exp) { return 1.0 - Math.Pow(1.0 - alpha, exp); }"},
    {"UnrealEaseInOut", "float UnrealEaseInOut(float alpha, float exp)\n{\n    return alpha < 0.5 ? Math.Pow(alpha * 2.0, exp) * 0.5 : UnrealEaseOut(alpha * 2.0 - 1.0, exp) * 0.5 + 0.5;\n}"},
    {"UnrealStepped", "float UnrealStepped(float alpha, int steps)\n{\n    if (steps <= 1 || alpha <= 0.0) return 0.0;\n    return alpha >= 1.0 ? 1.0 : Math.Floor(alpha * steps) / (steps - 1.0);\n}"},
    {"UnrealSinIn", "float UnrealSinIn(float alpha) { return 1.0 - Math.Cos(alpha * 1.5707963); }"},
    {"UnrealSinOut", "float UnrealSinOut(float alpha) { return Math.Sin(alpha * 1.5707963); }"},
    {"UnrealSinInOut", "float UnrealSinInOut(float alpha) { return alpha < 0.5 ? UnrealSinIn(alpha * 2.0) * 0.5 : UnrealSinOut(alpha * 2.0 - 1.0) * 0.5 + 0.5; }"},
    {"UnrealExpoIn", "float UnrealExpoIn(float alpha) { return alpha == 0.0 ? 0.0 : Math.Pow(2.0, 10.0 * (alpha - 1.0)); }"},
    {"UnrealExpoOut", "float UnrealExpoOut(float alpha) { return alpha == 1.0 ? 1.0 : 1.0 - Math.Pow(2.0, -10.0 * alpha); }"},
    {"UnrealExpoInOut", "float UnrealExpoInOut(float alpha) { return alpha < 0.5 ? UnrealExpoIn(alpha * 2.0) * 0.5 : UnrealExpoOut(alpha * 2.0 - 1.0) * 0.5 + 0.5; }"},
    {"UnrealCircularIn", "float UnrealCircularIn(float alpha) { return 1.0 - Math.Sqrt(1.0 - alpha * alpha); }"},
    {"UnrealCircularOut", "float UnrealCircularOut(float alpha) { return Math.Sqrt(1.0 - (alpha - 1.0) * (alpha - 1.0)); }"},
    {"UnrealCircularInOut", "float UnrealCircularInOut(float alpha) { return alpha < 0.5 ? UnrealCircularIn(alpha * 2.0) * 0.5 : UnrealCircularOut(alpha * 2.0 - 1.0) * 0.5 + 0.5; }"},
    {"UnrealFixedTurn", "float UnrealFixedTurn(float from, float to, float rate)\n{\n    if (rate == 0.0) return UnrealClampAxis(from);\n    if (rate >= 360.0) return UnrealClampAxis(to);\n"
                        "    float at = UnrealClampAxis(from);\n    float left = UnrealClampAxis(to) - at;\n    float most = Math.Abs(rate);\n"
                        "    if (left < 0.0) return UnrealClampAxis(-left < 180.0 ? at - Math.Min(-left, most) : at + Math.Min(left + 360.0, most));\n"
                        "    return UnrealClampAxis(left < 180.0 ? at + Math.Min(left, most) : at - Math.Min(360.0 - left, most));\n}"},
    {"UnrealMovingAverage", "float UnrealMovingAverage(float now, float past, float far, float least, float most)\n{\n"
                            "    float weight = far > 0.0 ? Math.Lerp(least, most, Math.Saturate(Math.Abs(now - past) / far)) : least;\n    return Math.Lerp(past, now, Math.Saturate(weight));\n}"},
    {"UnrealReflected", "float3 UnrealReflected(float3 way, float3 surface)\n{\n    float3 normal = UnrealSafeNormal(surface, 0.00000001);\n    return way - normal * (2.0 * Math.Dot(way, normal));\n}"},
    {"UnrealNormal3", "float4 UnrealNormal3(float4 v, float least) // FVector4::GetSafeNormal: a W of 1 where it has no length, as FVector4(0) has\n{\n    float size = Math.LengthSq(v.xyz);\n    return size > least ? float4(v.xyz / Math.Sqrt(size), 0.0) : float4(0, 0, 0, 1);\n}"},
    {"UnrealReflected3", "float4 UnrealReflected3(float4 way, float4 normal) { return normal * (2.0 * Math.Dot(way.xyz, normal.xyz)) - way; }"},
    {"UnrealOnLine", "float3 UnrealOnLine(float3 point, float3 origin, float3 way)\n{\n    float3 along = Math.Normalize(way);\n    return origin + along * Math.Dot(point - origin, along);\n}"},
    {"UnrealOnSegment", "float3 UnrealOnSegment(float3 point, float3 from, float3 to)\n{\n    float3 whole = to - from;\n    float at = Math.Dot(point - from, whole);\n    if (at <= 0.0) return from;\n"
                        "    float size = Math.Dot(whole, whole);\n    return size <= at ? to : from + whole * (at / size);\n}"},
    {"UnrealSlerped", "float3 UnrealSlerped(float3 a, float3 b, float alpha) { return UnrealTurnedBy(a, UnrealBetween(a, b), alpha); }"},
    {"UnrealSlerpedNormals", "float3 UnrealSlerpedNormals(float3 a, float3 b, float alpha) { return UnrealTurnedBy(a, UnrealBetweenOf(a, b, 1.0), alpha); }"},
    {"UnrealTurnedBy", "float3 UnrealTurnedBy(float3 v, quaternion turn, float alpha) // By some of a turn\n{\n    return Math.Rotate(quaternion.AxisAngle(UnrealAxisOf(turn), UnrealAcos(turn.value.w) * 2.0 * alpha), v);\n}"},
    {"UnrealTurnedAbout", "float3 UnrealTurnedAbout(float3 v, float angle, float3 axis) // FVector::RotateAngleAxis, of any axis\n{\n    float c = Math.Cos(angle);\n"
                          "    return axis * (Math.Dot(axis, v) * (1.0 - c)) + v * c + Math.Cross(axis, v) * Math.Sin(angle);\n}"},
    {"UnrealAcos", "float UnrealAcos(float x) { return Math.Acos(x < -1.0 ? -1.0 : x < 1.0 ? x : 1.0); } // What rounding took past 1 is 1, as FMath has it"},
    {"UnrealAsin", "float UnrealAsin(float x) { return Math.Asin(x < -1.0 ? -1.0 : x < 1.0 ? x : 1.0); } // What rounding took past 1 is 1, as FMath has it"},
    {"UnrealFractional", "float UnrealFractional(float x) { return x - Math.Trunc(x); }"},
    {"UnrealSnapped", "float3 UnrealSnapped(float3 v, float grid) { return float3(UnrealGridSnap(v.x, grid), UnrealGridSnap(v.y, grid), UnrealGridSnap(v.z, grid)); }"},
    {"UnrealSigns", "float3 UnrealSigns(float3 v) { return float3(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0, v.z >= 0.0 ? 1.0 : -1.0); }"},
    {"UnrealReciprocal", "float3 UnrealReciprocal(float3 v) { return float3(v.x != 0.0 ? 1.0 / v.x : 3.4e38, v.y != 0.0 ? 1.0 / v.y : 3.4e38, v.z != 0.0 ? 1.0 / v.z : 3.4e38); }"},
    {"UnrealProjection", "float3 UnrealProjection(float3 v) { return float3(v.x / v.z, v.y / v.z, 1.0); }"},
    {"UnrealHeading", "float UnrealHeading(float3 v)\n{\n    float2 way = Math.Normalize(v.xy);\n    return way.y < 0.0 ? -UnrealAcos(way.x) : UnrealAcos(way.x);\n}"},
    {"UnrealSpherical", "float2 UnrealSpherical(float3 v) { return float2(UnrealAcos(v.z / Math.Length(v)), Math.Atan2(v.y, v.x)); }"},
    {"UnrealFromSpherical", "float3 UnrealFromSpherical(float2 v) { return float3(Math.Cos(v.y) * Math.Sin(v.x), Math.Sin(v.y) * Math.Sin(v.x), Math.Cos(v.x)); }"},
    {"UnrealUniform", "bool UnrealUniform(float3 v, float by) { return Math.Abs(v.x - v.y) <= by && Math.Abs(v.x - v.z) <= by && Math.Abs(v.y - v.z) <= by; }"},
    {"UnrealClampedToSize2D", "float3 UnrealClampedToSize2D(float3 v, float least, float most)\n{\n    float size = Math.Length(v.xy);\n"
                              "    return size > 0.0001 ? float3(v.xy / size * Math.Clamp(size, least, most), v.z) : float3(0, 0, v.z);\n}"},
    {"UnrealShortestArc", "quaternion UnrealShortestArc(quaternion a, quaternion b) { return Math.Dot(a.value, b.value) >= 0.0 ? a : quaternion(-a.value); }"},
    {"UnrealLogOf", "quaternion UnrealLogOf(quaternion turn) // FQuat::Log\n{\n    float4 q = turn.value;\n    float angle = Math.Abs(q.w) < 1.0 ? Math.Acos(q.w) : 0.0;\n    float s = Math.Sin(angle);\n"
                    "    return quaternion(float4(Math.Abs(s) >= 0.00000001 ? q.xyz * (angle / s) : q.xyz, 0.0));\n}"},
    {"UnrealExpOf", "quaternion UnrealExpOf(quaternion turn) // FQuat::Exp\n{\n    float3 v = turn.value.xyz;\n    float angle = Math.Length(v);\n    float s = Math.Sin(angle);\n"
                    "    return quaternion(float4(Math.Abs(s) >= 0.00000001 ? v * (s / angle) : v, Math.Cos(angle)));\n}"},
    {"UnrealFInterpTo", "float UnrealFInterpTo(float at, float to, float dt, float speed)\n{\n    float left = to - at;\n    if (speed <= 0.0 || left * left < 0.00000001) return to;\n    return at + left * Math.Saturate(dt * speed);\n}"},
    {"UnrealFInterpConstantTo", "float UnrealFInterpConstantTo(float at, float to, float dt, float speed)\n{\n    float left = to - at;\n    if (left * left < 0.00000001) return to;\n    return at + Math.Clamp(left, -speed * dt, speed * dt);\n}"},
    {"UnrealVInterpTo", "float3 UnrealVInterpTo(float3 at, float3 to, float dt, float speed)\n{\n    float3 left = to - at;\n    if (speed <= 0.0 || Math.LengthSq(left) < 0.0001) return to;\n    return at + left * Math.Saturate(dt * speed);\n}\n"
                        "float2 UnrealVInterpTo(float2 at, float2 to, float dt, float speed)\n{\n    float2 left = to - at;\n    if (speed <= 0.0 || Math.LengthSq(left) < 0.0001) return to;\n    return at + left * Math.Saturate(dt * speed);\n}"},
    {"UnrealVInterpConstantTo", "float3 UnrealVInterpConstantTo(float3 at, float3 to, float dt, float speed)\n{\n    float3 left = to - at;\n    float far = Math.Length(left);\n    float step = speed * dt;\n    if (far <= step) return to;\n    return step > 0.0 ? at + left / far * step : at;\n}\n"
                                "float2 UnrealVInterpConstantTo(float2 at, float2 to, float dt, float speed)\n{\n    float2 left = to - at;\n    float far = Math.Length(left);\n    float step = speed * dt;\n    if (far <= step) return to;\n    return step > 0.0 ? at + left / far * step : at;\n}"},
    {"UnrealDegrees", "float3 UnrealDegrees(quaternion turn) // FQuat::Rotator: its pitch, yaw and roll\n{\n    float4 q = turn.value;\n    float up = q.z * q.x - q.w * q.y;\n    if (Math.Abs(up) > 0.4999995)\n    {\n        float side = up < 0.0 ? -1.0 : 1.0;\n"
                      "        return float3(90.0 * side, UnrealUnwindDegrees(side * 2.0 * Math.Degrees(Math.Atan2(q.x, q.w))), 0.0);\n    }\n    return float3(Math.Degrees(Math.Asin(2.0 * up)), Math.Degrees(Math.Atan2(2.0 * (q.w * q.z + q.x * q.y), 1.0 - 2.0 * (q.y * q.y + q.z * q.z))),\n"
                      "        Math.Degrees(Math.Atan2(-2.0 * (q.w * q.x + q.y * q.z), 1.0 - 2.0 * (q.x * q.x + q.y * q.y))));\n}"},
    {"UnrealRInterpTo", "float3 UnrealRInterpTo(float3 at, float3 to, float dt, float speed)\n{\n    if (dt == 0.0 || at == to) return at;\n    if (speed <= 0.0) return to;\n    float3 left = UnrealNormalized(to - at);\n"
                        "    if (UnrealEquals(left, float3(0), 0.0001)) return to;\n    return UnrealNormalized(at + left * Math.Saturate(dt * speed));\n}"},
    {"UnrealRInterpConstantTo", "float3 UnrealRInterpConstantTo(float3 at, float3 to, float dt, float speed)\n{\n    if (dt == 0.0 || at == to) return at;\n    if (speed <= 0.0) return to;\n"
                                "    return UnrealNormalized(at + Math.Clamp(UnrealNormalized(to - at), -speed * dt, speed * dt));\n}"},
    {"UnrealToward", "float3 UnrealToward(float3 v) { return float3(Math.Degrees(Math.Atan2(v.z, Math.Length(v.xy))), Math.Degrees(Math.Atan2(v.y, v.x)), 0.0); }"},
    {"UnrealDistSquared2D", "float UnrealDistSquared2D(float3 a, float3 b) { return Math.LengthSq(a.xy - b.xy); }"},
    {"UnrealDist2D", "float UnrealDist2D(float3 a, float3 b) { return Math.Distance(a.xy, b.xy); }"},
    {"UnrealCross2D", "float UnrealCross2D(float2 a, float2 b) { return a.x * b.y - a.y * b.x; }"},
    {"UnrealProjectOnTo", "float3 UnrealProjectOnTo(float3 v, float3 onto) { return onto * (Math.Dot(v, onto) / Math.LengthSq(onto)); }"},
    {"UnrealProjectOnToNormal", "float3 UnrealProjectOnToNormal(float3 v, float3 normal) { return normal * Math.Dot(v, normal); }"},
    {"UnrealPlaneProject", "float3 UnrealPlaneProject(float3 v, float3 normal) { return v - UnrealProjectOnToNormal(v, normal); }"},
    {"UnrealClampedToMaxSize", "float3 UnrealClampedToMaxSize(float3 v, float most)\n{\n    if (most < 0.0001) return float3(0, 0, 0);\n    float squared = Math.LengthSq(v);\n    return squared > most * most ? v * (most / Math.Sqrt(squared)) : v;\n}"},
    {"UnrealClampedToMaxSize2D", "float3 UnrealClampedToMaxSize2D(float3 v, float most)\n{\n    if (most < 0.0001) return float3(0, 0, v.z);\n    float squared = Math.LengthSq(v.xy);\n    return squared > most * most ? float3(v.xy * (most / Math.Sqrt(squared)), v.z) : v;\n}"},
    {"UnrealClampedToSize", "float3 UnrealClampedToSize(float3 v, float least, float most)\n{\n    float size = Math.Length(v);\n    return size > 0.0001 ? v / size * Math.Clamp(size, least, most) : float3(0, 0, 0);\n}"},
    {"UnrealEquals", "bool UnrealEquals(float3 a, float3 b, float by) { return Math.Abs(a.x - b.x) <= by && Math.Abs(a.y - b.y) <= by && Math.Abs(a.z - b.z) <= by; }\n"
                     "bool UnrealEquals(float2 a, float2 b, float by) { return Math.Abs(a.x - b.x) <= by && Math.Abs(a.y - b.y) <= by; }\n"
                     "bool UnrealEquals(float4 a, float4 b, float by) { return UnrealEquals(a.xyz, b.xyz, by) && Math.Abs(a.w - b.w) <= by; }"},
    {"UnrealSizeSquared", "int UnrealSizeSquared(int2 v) { return v.x * v.x + v.y * v.y; }"},
    {"UnrealSize", "int UnrealSize(int2 v) { return int(Math.Sqrt(double(v.x) * double(v.x) + double(v.y) * double(v.y))); }\n"
                   "int UnrealSize(int3 v) { return int(Math.Sqrt(double(v.x) * double(v.x) + double(v.y) * double(v.y) + double(v.z) * double(v.z))); }"},
    {"UnrealLeast", "int UnrealLeast(int2 v) { return Math.Min(v.x, v.y); }\nint UnrealLeast(int3 v) { return Math.Min(Math.Min(v.x, v.y), v.z); }\nfloat UnrealLeast(float3 v) { return Math.Min(Math.Min(v.x, v.y), v.z); }"},
    {"UnrealMost", "int UnrealMost(int2 v) { return Math.Max(v.x, v.y); }\nint UnrealMost(int3 v) { return Math.Max(Math.Max(v.x, v.y), v.z); }\nfloat UnrealMost(float3 v) { return Math.Max(Math.Max(v.x, v.y), v.z); }"},
    {"UnrealText", "string UnrealText(float2 v) { return $\"X={double(v.x):F3} Y={double(v.y):F3}\"; }\nstring UnrealText(float3 v) { return $\"X={double(v.x):F3} Y={double(v.y):F3} Z={double(v.z):F3}\"; }\n"
                   "string UnrealText(float4 v) { return $\"X={double(v.x):F3} Y={double(v.y):F3} Z={double(v.z):F3} W={double(v.w):F3}\"; }\nstring UnrealText(int2 v) { return $\"X={v.x} Y={v.y}\"; }\n"
                   "string UnrealText(int3 v) { return $\"X={v.x} Y={v.y} Z={v.z}\"; }"},
    {"UnrealTurnText", "string UnrealTurnText(float3 v) { return $\"P={double(v.x):F6} Y={double(v.y):F6} R={double(v.z):F6}\"; }"},
    {"UnrealQuatText", "string UnrealQuatText(quaternion v) { return $\"X={double(v.value.x):F9} Y={double(v.value.y):F9} Z={double(v.value.z):F9} W={double(v.value.w):F9}\"; }"},
    {"UnrealRotated", "float2 UnrealRotated(float2 v, float degrees)\n{\n    float s = Math.Sin(Math.Radians(degrees));\n    float c = Math.Cos(Math.Radians(degrees));\n    return float2(v.x * c - v.y * s, v.x * s + v.y * c);\n}"},
    // Of text (texts.inc)
    {"UnrealPadZeros", "string UnrealPadZeros(string text, int width) // After its sign\n{\n    int sign = text.StartsWith('-') || text.StartsWith('+') ? 1 : 0;\n"
                      "    return text.Substring(0, sign) + text.Substring(sign).PadLeft(width - sign, '0');\n}"},
    {"UnrealSigned", "string UnrealSigned(string number) { return number.StartsWith('-') ? number : \"+\" + number; }"},
    {"UnrealMid", "string UnrealMid(string text, int from, int count)\n{\n    int start = Math.Max(from, 0);\n    return text.Substring(start, count - (start - from));\n}"},
    {"UnrealIsWhitespace", "bool UnrealIsWhitespace(char c) { return c == ' ' || (c >= char(9) && c <= char(13)); }"},
    {"UnrealIsDigit", "bool UnrealIsDigit(char c) { return c >= '0' && c <= '9'; }"},
    {"UnrealIsUpper", "bool UnrealIsUpper(char c) { return c >= 'A' && c <= 'Z'; }"},
    {"UnrealIsLower", "bool UnrealIsLower(char c) { return c >= 'a' && c <= 'z'; }"},
    {"UnrealIsAlpha", "bool UnrealIsAlpha(char c) { return UnrealIsUpper(c) || UnrealIsLower(c); }"},
    {"UnrealIsAlnum", "bool UnrealIsAlnum(char c) { return UnrealIsAlpha(c) || UnrealIsDigit(c); }"},
    {"UnrealIsPunct", "bool UnrealIsPunct(char c) { return c > ' ' && c < char(127) && !UnrealIsAlnum(c); }"},
    {"UnrealIsHexDigit", "bool UnrealIsHexDigit(char c) { return UnrealIsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }"},
    {"UnrealToUpper", "char UnrealToUpper(char c) { return UnrealIsLower(c) ? char(c - 32) : c; }"},
    {"UnrealToLower", "char UnrealToLower(char c) { return UnrealIsUpper(c) ? char(c + 32) : c; }"},
    {"UnrealTrimStart", "string UnrealTrimStart(string text)\n{\n    mut int from = 0;\n    while (from < text.length && UnrealIsWhitespace(text[from])) from++;\n"
                       "    return text.Substring(from);\n}"},
    {"UnrealTrimEnd", "string UnrealTrimEnd(string text)\n{\n    mut int end = text.length;\n    while (end > 0 && UnrealIsWhitespace(text[end - 1])) end--;\n"
                     "    return text.Substring(0, end);\n}"},
    {"UnrealReverse", "string UnrealReverse(string text)\n{\n    mut string turned = \"\";\n    for (mut int i = text.length - 1; i >= 0; i--) turned += text[i];\n    return turned;\n}"},
    {"UnrealFindFrom", "int UnrealFindFrom(string text, string what, int from) // Where `what` first is from there on, -1 for all of it\n{\n"
                      "    return text.IndexOf(what, from == -1 || text.length == 0 ? 0 : Math.Clamp(from, 0, text.length - 1));\n}"},
    {"UnrealFindLast", "int UnrealFindLast(string text, string what, int from) // ...and where it last is, before there\n{\n"
                      "    int end = from == -1 || from >= text.length ? text.length : Math.Max(from, 0);\n"
                      "    return what.length == 0 ? end - 1 : text.Substring(0, end).LastIndexOf(what);\n}"},
    {"UnrealFindChar", "bool UnrealFindChar(string text, char c, mut int at)\n{\n    at = text.IndexOf(c);\n    return at >= 0;\n}"},
    {"UnrealFindLastChar", "bool UnrealFindLastChar(string text, char c, mut int at)\n{\n    at = text.LastIndexOf(c);\n    return at >= 0;\n}"},
    {"UnrealStartsWith", "bool UnrealStartsWith(string text, string part, bool exact) // Nothing starts with nothing\n{\n    string there = text.Substring(0, part.length);\n"
                        "    return part.length > 0 && (exact ? there == part : there.ToLower() == part.ToLower());\n}"},
    {"UnrealEndsWith", "bool UnrealEndsWith(string text, string part, bool exact)\n{\n    if (part.length == 0 || text.length < part.length) return false;\n"
                      "    string there = text.Substring(text.length - part.length);\n    return exact ? there == part : there.ToLower() == part.ToLower();\n}"},
    {"UnrealRemoveFromStart", "bool UnrealRemoveFromStart(mut string text, string part, bool exact)\n{\n    if (!UnrealStartsWith(text, part, exact)) return false;\n"
                             "    text = text.Substring(part.length);\n    return true;\n}"},
    {"UnrealRemoveFromEnd", "bool UnrealRemoveFromEnd(mut string text, string part, bool exact)\n{\n    if (!UnrealEndsWith(text, part, exact)) return false;\n"
                           "    text = text.Substring(0, text.length - part.length);\n    return true;\n}"},
    {"UnrealReplace", "string UnrealReplace(string text, string from, string to) // Whatever the case of `from` in it\n{\n    if (from.length == 0) return text;\n"
                     "    string small = text.ToLower();\n    string what = from.ToLower();\n    mut string made = \"\";\n    mut int start = 0;\n"
                     "    for (mut int at = small.IndexOf(what); at >= 0; at = small.Substring(start).IndexOf(what))\n    {\n        made += text.Substring(start, at) + to;\n"
                     "        start += at + from.length;\n    }\n    return made + text.Substring(start);\n}"},
    {"UnrealReplaceIn", "int UnrealReplaceIn(mut string text, string from, string to, bool exact) // How many it replaced\n{\n    if (from.length == 0) return 0;\n"
                       "    string all = exact ? text : text.ToLower();\n    string what = exact ? from : from.ToLower();\n    mut int count = 0;\n    mut int start = 0;\n"
                       "    for (mut int at = all.IndexOf(what); at >= 0; at = all.Substring(start).IndexOf(what))\n    {\n        start += at + what.length;\n        count++;\n    }\n"
                       "    if (count > 0) text = exact ? text.Replace(from, to) : UnrealReplace(text, from, to);\n    return count;\n}"},
    {"UnrealRemoveAt", "string UnrealRemoveAt(string text, int at, int count)\n{\n    int left = Math.Clamp(count, 0, Math.Max(text.length - at, 0));\n"
                      "    return at < 0 ? text : text.Substring(0, at) + text.Substring(at + left);\n}"},
    {"UnrealSplit", "bool UnrealSplit(string text, int at, int size, mut string left, mut string right)\n{\n    if (at < 0) return false;\n    string before = text.Substring(0, at);\n"
                   "    string after = text.Substring(at + size);\n    left = before;\n    right = after;\n    return true;\n}"},
    {"UnrealSplitLeft", "bool UnrealSplitLeft(string text, int at, mut string left)\n{\n    if (at >= 0) left = text.Substring(0, at);\n    return at >= 0;\n}"},
    {"UnrealSplitRight", "bool UnrealSplitRight(string text, int at, int size, mut string right)\n{\n    if (at >= 0) right = text.Substring(at + size);\n    return at >= 0;\n}"},
    {"UnrealParseIntoArray", "int UnrealParseIntoArray(string text, string by, bool cull, mut List<string> into)\n{\n    into.Clear();\n    if (by.length == 0) return 0;\n"
                            "    string small = text.ToLower();\n    string what = by.ToLower();\n    mut int start = 0;\n    mut int at = small.IndexOf(what);\n    while (at >= 0)\n    {\n"
                            "        if (at > 0 || !cull) into.Add(text.Substring(start, at));\n        start += at + by.length;\n        at = small.Substring(start).IndexOf(what);\n    }\n"
                            "    if (start < text.length || !cull) into.Add(text.Substring(start));\n    return into.count;\n}"},
    {"UnrealFindSubstring", "int UnrealFindSubstring(string text, string what, bool exact, bool last, int from)\n{\n    string all = exact ? text : text.ToLower();\n"
                            "    string part = exact ? what : what.ToLower();\n    return last ? UnrealFindLast(all, part, from) : UnrealFindFrom(all, part, from);\n}"},
    {"UnrealMatchesWildcard", "bool UnrealMatchesWildcard(string text, string wildcard) // * is any text, and ? is one character or none\n{\n"
                              "    mut List<bool> at = default; // Whether what's been read of the text gets that far in the wildcard\n"
                              "    for (mut int i = 0; i <= wildcard.length; i++) at.Add(i == 0 || (at[i - 1] && (wildcard[i - 1] == '*' || wildcard[i - 1] == '?')));\n"
                              "    foreach (var c in text)\n    {\n        mut bool before = false;\n        for (mut int i = 0; i <= wildcard.length; i++)\n        {\n"
                              "            bool was = at[i];\n            char one = i > 0 ? wildcard[i - 1] : '\\0';\n            bool wild = one == '*' || one == '?';\n"
                              "            at[i] = (was && wildcard[i] == '*') || (before && (one == c || wild)) || (i > 0 && wild && at[i - 1]);\n            before = was;\n"
                              "        }\n    }\n    return at[wildcard.length];\n}"},
    {"UnrealParsed", "List<string> UnrealParsed(string text, string by, bool cull)\n{\n    mut List<string> parts = default;\n"
                     "    UnrealParseIntoArray(text, by, cull, parts);\n    return parts;\n}"},
    {"UnrealCharacters", "List<string> UnrealCharacters(string text)\n{\n    mut List<string> all = default;\n    foreach (var c in text) all.Add($\"{c}\");\n    return all;\n}"},
    {"UnrealTimeText", "string UnrealTimeText(float seconds) // Minutes, seconds and hundredths: 01:05.50\n{\n    float all = Math.Abs(seconds);\n"
                       "    int minutes = int(Math.Floor(all / 60));\n    int whole = int(Math.Floor(all - minutes * 60));\n    string start = seconds < 0 ? \"-\" : \"\";\n"
                       "    return $\"{start}{minutes:D2}:{whole:D2}.{int(Math.Floor((all - Math.Floor(all)) * 100)):D2}\";\n}"},
    {"UnrealJoin", "string UnrealJoin(List<string> parts, string by)\n{\n    mut string all = \"\";\n    for (mut int i = 0; i < parts.count; i++) all += i > 0 ? by + parts[i] : parts[i];\n"
                  "    return all;\n}"},
    {"UnrealIsValidIndex", "bool UnrealIsValidIndex(string text, int at) { return at >= 0 && at < text.length; }"},
    {"UnrealIsNumeric", "bool UnrealIsNumeric(string text)\n{\n    mut bool dot = false;\n    for (mut int i = text.StartsWith('-') || text.StartsWith('+') ? 1 : 0; i < text.length; i++)\n    {\n"
                       "        if (text[i] == '.' && !dot) dot = true;\n        else if (!UnrealIsDigit(text[i])) return false;\n    }\n    return text.length > 0;\n}"},
    {"UnrealAtoi64", "long UnrealAtoi64(string text) // The number it starts with, 0 for none\n{\n    mut int i = 0;\n    while (UnrealIsWhitespace(text[i])) i++;\n"
                    "    bool below = text[i] == '-';\n    if (below || text[i] == '+') i++;\n    mut long n = 0;\n    for (; UnrealIsDigit(text[i]); i++)\n    {\n"
                    "        int digit = text[i] - '0';\n"
                    "        if (n < -922337203685477580 || (n == -922337203685477580 && digit > (below ? 8 : 7))) return below ? -9223372036854775807 - 1 : 9223372036854775807;\n"
                    "        n = n * 10 - digit;\n    }\n    return below ? n : -n;\n}"},
    {"UnrealAtoi", "int UnrealAtoi(string text) { return int(Math.Clamp(UnrealAtoi64(text), -2147483648, 2147483647)); }"},
    {"UnrealAtod", "double UnrealAtod(string text) // The number it starts with, 0 for none\n{\n    mut int from = 0;\n    while (UnrealIsWhitespace(text[from])) from++;\n"
                  "    if (text[from] == '+') from++;\n    mut int end = text[from] == '-' ? from + 1 : from;\n    while (UnrealIsDigit(text[end])) end++;\n"
                  "    if (text[end] == '.') end++;\n    while (UnrealIsDigit(text[end])) end++;\n    if (text[end] == 'e' || text[end] == 'E')\n    {\n        mut int more = end + 1;\n"
                  "        if (text[more] == '-' || text[more] == '+') more++;\n        if (UnrealIsDigit(text[more]))\n        {\n            while (UnrealIsDigit(text[more])) more++;\n"
                  "            end = more;\n        }\n    }\n    mut double x = 0;\n    if (!double.TryParse(text.Substring(from, end - from).Replace(\"+\", \"\"), out x)) return 0;\n"
                  "    return x;\n}"},
    {"UnrealToBool", "bool UnrealToBool(string text)\n{\n    string small = text.ToLower();\n    return small == \"true\" || small == \"yes\" || small == \"on\" || UnrealAtoi(text) != 0;\n}"},
    {"UnrealSaysZero", "bool UnrealSaysZero(string text) // Whether what reads as 0 is one\n{\n    mut int i = 0;\n"
                      "    while (UnrealIsWhitespace(text[i]) || text[i] == '-' || text[i] == '+') i++;\n    while (text[i] == '.') i++;\n    return text[i] == '0';\n}"},
    {"UnrealFindText", "int UnrealFindText(List<string> all, string one) // As FString's == finds it, whatever its case\n{\n    string small = one.ToLower();\n"
                      "    for (mut int i = 0; i < all.count; i++)\n    {\n        if (all[i].ToLower() == small) return i;\n    }\n    return -1;\n}"},
    {"UnrealRemoveText", "bool UnrealRemoveText(mut List<string> all, string one)\n{\n    int at = UnrealFindText(all, one);\n    if (at >= 0) all.RemoveAt(at);\n    return at >= 0;\n}"},
};

_Static_assert(sizeof functions / sizeof *functions <= 64 * sizeof(unreal_sums) / sizeof(unsigned long long), "a flag for each");

static bool is_written(const unreal_sums *written, const size_t i)
{
    return written->bits[i / 64] >> i % 64 & 1;
}

const unreal_sum *unreal_sum_of(const str of, const str name)
{
    for (size_t i = 0; i < sizeof sums / sizeof *sums; i++)
        if (str_eq_c(of, sums[i].of) && str_eq_c(name, sums[i].name)) return &sums[i];
    return NULL;
}

void unreal_sum_need(const char *form, unreal_sums *written)
{
    for (const char *at = strstr(form, "Unreal"); at; at = strstr(at + 1, "Unreal")) {
        const size_t size = strspn(at, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
        for (size_t i = 0; i < sizeof functions / sizeof *functions; i++) {
            if (strlen(functions[i].name) != size || memcmp(functions[i].name, at, size) != 0 || is_written(written, i)) continue;
            written->bits[i / 64] |= 1ull << i % 64;
            unreal_sum_need(functions[i].code, written);
        }
    }
}

const char *unreal_sum_code(const unreal_sums *written, const int nth)
{
    int at = 0;
    for (size_t i = 0; i < sizeof functions / sizeof *functions; i++)
        if (is_written(written, i) && at++ == nth) return functions[i].code;
    return NULL;
}
