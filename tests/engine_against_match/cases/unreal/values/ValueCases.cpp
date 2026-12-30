// What code works out, with nothing in the world: numbers, vectors, turns, lists, tables, text and curves

#include "Curves.h"
#include "Doubles.h"
#include "Integers.h"
#include "Least.h"
#include "Lists.h"
#include "Numbers.h"
#include "Scene.h"
#include "Tables.h"
#include "Texts.h"
#include "Turns.h"
#include "Vectors.h"

using namespace Against;

namespace
{
	// What a class works out, all of what it says it does
	template <typename T>
	void Works(const TCHAR* Name, const FString& Says, const TCHAR* Of, double Within = 0.01, TFunction<void(T&)> Set = {})
	{
		Scene(Name, 1, Says, [=]
		{
			Watch(TEXT("it"), Put<T>(V(0, 0, 0), [&](T& Is) { if (Set) Set(Is); }), Of);
			Allow(TEXT("number"), Within);
			Allow(TEXT("turn"), 0.1);
		});
	}
	void Key(FRuntimeFloatCurve& To, float Time, float Value, ERichCurveInterpMode How)
	{
		FRichCurve* Is = To.GetRichCurve();
		Is->SetKeyInterpMode(Is->AddKey(Time, Value), How);
	}
}

CASES(values)
{
	Works<ANumbers>(TEXT("math/rounding"), TEXT("Every way FMath rounds and cuts."), TEXT("Round RoundHalf Floor Ceil Trunc Whole Frac Fractional Mod ModOdd Wrap Clamped Sign Snapped"));
	Works<ANumbers>(TEXT("math/blending"), TEXT("Lerps, eases and maps of a range."), TEXT("Lerped Eased EasedIn Smooth Mapped MappedClamped Percent"));
	Works<ANumbers>(TEXT("math/functions"), TEXT("Powers, roots and trigonometry."), TEXT("Powered Rooted Logged Exped Sine Cosine Tangent ArcSine ArcTangent ArcTangent2 bNear bZero"));
	Works<AIntegers>(TEXT("integers/bytes"), TEXT("Bytes that go over their end."), TEXT("Small Added Taken Times Sum"));
	Works<AIntegers>(TEXT("integers/signs"), TEXT("Whole numbers below 0 divided and shifted."), TEXT("Divided Left Shifted ShiftedDown Bits Not Half Clamped"));
	Works<AIntegers>(TEXT("integers/ends"), TEXT("Whole numbers that go over their end."), TEXT("Wraps Long Cut Hashed"));
	Works<ALeast>(TEXT("integers/least_and_most"), TEXT("The least and the most seen, which begin at MAX_int32 and MIN_int32."), TEXT("Lowest Highest"));
	Works<ADoubles>(TEXT("doubles/fields"), TEXT("A double counts on where a float stands still."), TEXT("Units Tenths"));
	Works<AFarVector>(TEXT("doubles/vectors"), TEXT("A vector 100 km away goes on by a quarter of a centimeter."), TEXT("Units"));
	Works<ATurns>(TEXT("turns/rotators"), TEXT("Rotators as ways and back, summed and put together."), TEXT("Ahead Rotated Back OfWay OfQuat Sum Normal Composed Between LooksAt Yaw"));
	Works<ATurns>(TEXT("turns/quaternions"), TEXT("Quaternions multiplied, slerped and about an axis."), TEXT("Product Slerped About Inverse Apart"));
	Works<ATurns>(TEXT("turns/angles"), TEXT("Angles unwound, clamped and told apart."), TEXT("Unwound Delta Clamped Clamps"));
	Works<ATurns>(TEXT("turns/transforms"), TEXT("A point in and out of transforms, and two of them put together."), TEXT("InSpace OutOfSpace InBoth OfBoth"));
	Works<AVectors>(TEXT("vectors/of_a_way"), TEXT("Sizes, normals, distances and products of vectors."), TEXT("Safe Safe2D Size Size2D Dist DistXY Dot Cross Project OnPlane Mirror Reflect About"));
	Works<AVectors>(TEXT("vectors/normalize"), TEXT("Normalize of a small vector, with a tolerance."), TEXT("Normalized bDid"));
	Works<AVectors>(TEXT("vectors/limits"), TEXT("Vectors clamped, snapped, compared and on a segment."), TEXT("Clamped Clamped2D Lerped Snapped Smallest Largest bNear bSame Closest OnSegment"));
	Works<AVectors>(TEXT("vectors/follow"), TEXT("What goes after a value with each InterpTo."), TEXT("Interped InterpedConstant Follows FollowsConstant Turns TurnsConstant"), 0.05);
	Works<ALists>(TEXT("lists/of_numbers"), TEXT("An array after each thing done to it."), TEXT("Holds Gave Found bHas"));
	Works<ALists>(TEXT("lists/stable_sort"), TEXT("A table of scores by StableSort."), TEXT("Ranks"));
	Works<ASorted>(TEXT("lists/sort"), TEXT("A table of scores by Sort, some of them alike."), TEXT("Ranks"));
	Works<ATables>(TEXT("tables/maps"), TEXT("A map that is added to and taken from, in the order a loop goes."), TEXT("Pairs Many Gave Ref bHas"));
	Works<ATables>(TEXT("tables/names"), TEXT("A map by name, whose case doesn't count."), TEXT("Names"));
	Works<ATables>(TEXT("tables/sets"), TEXT("A set, in the order a loop goes."), TEXT("Set"));
	Works<ATexts>(TEXT("texts/numbers"), TEXT("Numbers written in each way."), TEXT("Numbers Floats Sanitized Vector Clock Read ReadFloat"));
	Works<ATexts>(TEXT("texts/words"), TEXT("Text cut, joined, searched and compared."), TEXT("Cased Parts Cut Long At bSame bSameCase bBegins"));
	Works<ACurved>(TEXT("curves/floats"), TEXT("Three curves, before their first key and past their last."), TEXT("OnLinear OnCubic OnSteps"), 0.05, [](ACurved& Is)
	{
		const ERichCurveInterpMode How[] = { RCIM_Linear, RCIM_Cubic, RCIM_Constant };
		FRuntimeFloatCurve* const All[] = { &Is.Linear, &Is.Cubic, &Is.Steps };
		for (int32 i = 0; i < 3; i++)
		{
			Key(*All[i], 0, 10, How[i]);
			Key(*All[i], 0.5f, 100, How[i]);
			Key(*All[i], 1, 40, How[i]);
			Key(*All[i], 1.5f, 60, How[i]);
			All[i]->GetRichCurve()->AutoSetTangents();
		}
	});
}
