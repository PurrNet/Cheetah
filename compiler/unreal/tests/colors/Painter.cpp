#include "Painter.h"
#include "Kismet/KismetMathLibrary.h"

const FLinearColor APainter::House(0.8f, 0.3f, 0.1f, 0.5f);

static const FColor Warnings[] = { FColor::Red, FColor(255, 200, 0), FColor(0x80102030u) };

void APainter::Flash(FLinearColor With, const FColor& Edge)
{
	Flashed = With;
	FlashedEdge = Edge;
}

void APainter::Work()
{
	Kept();
	Sums();
	Hues();
	Bytes();
	Library();
}

// Kept in fields, lists, structs and locals, given to functions and changed
void APainter::Kept()
{
	Say(TEXT("wall"), Wall);
	Say(TEXT("bare"), Bare == FLinearColor(0, 0, 0, 0) || Bare.A >= 0); // Unreal leaves one that is given nothing unset
	Say(TEXT("door"), Door);
	Say(TEXT("house"), House);
	Say(TEXT("coat"), Coat.Base);
	Say(TEXT("trim"), Coat.Trim);
	Wall = House;
	Wall.A = 1;
	Tint(Wall, 0.5f);
	Say(TEXT("tinted"), Wall);
	Coat.Base = Wall;
	Coat.Base.R += 0.25f;
	Coat.Trim.G = 99;
	Say(TEXT("coat now"), Coat.Base);
	Say(TEXT("trim now"), Coat.Trim);
	FLacquer Shiny;
	Shiny.R = Shiny.Gloss;
	Shiny.G = 0.25f;
	Shiny.B = Shiny.A = 1;
	const FLinearColor Dull = Shiny;
	Say(TEXT("lacquer"), Dull * 0.5f);
	Say(TEXT("and its own way"), Shiny.GetMax());
	Say(TEXT("no color's red"), FLinearColor(0, 0, 0, 0).R + FLinearColor::Red.R);
	Say(TEXT("same"), Coat.Base == Wall);
	Say(TEXT("other"), Coat.Base != Wall);
	for (int32 i = 0; i < 4; i++) Pots.Add(FLinearColor(i * 0.25f, 1 - i * 0.25f, 0.5f));
	Pots[1] = Pots[2] + Pots[3];
	Pots[2].G = 2;
	for (const FLinearColor& Pot : Pots) Say(TEXT("pot"), Pot);
	Tins = { FColor::White, FColor::Black, FColor::Transparent };
	Tins.Add(FColor::Turquoise);
	Tins[0].A = 7;
	for (const FColor& Tin : Tins) Say(TEXT("tin"), Tin);
	Say(TEXT("found"), Tins.Contains(FColor::Black));
	for (const FColor& One : Warnings) Say(TEXT("warning"), One);
	const FLinearColor Named[] = { FLinearColor::Gray, FLinearColor::Black, FLinearColor::Transparent, FLinearColor::Red, FLinearColor::Green, FLinearColor::Blue, FLinearColor::Yellow };
	for (const FLinearColor& One : Named) Say(TEXT("named"), One);
	const FColor Bright[] = { FColor::Green, FColor::Blue, FColor::Yellow, FColor::Cyan, FColor::Magenta, FColor::Orange, FColor::Purple, FColor::Silver, FColor::Emerald };
	for (const FColor& One : Bright) Say(TEXT("bright"), One);
}

void APainter::Sums()
{
	const FLinearColor A(0.1f, 0.7f, 0.3f, 0.9f), B(0.4f, 0.2f, 0.6f, 0.5f);
	Say(TEXT("plus"), A + B);
	Say(TEXT("minus"), A - B);
	Say(TEXT("times"), A * B);
	Say(TEXT("over"), A / B);
	Say(TEXT("doubled"), A * 2);
	Say(TEXT("scaled"), 0.3f * A);
	Say(TEXT("thirds"), A / 3);
	FLinearColor C = A;
	C += B;
	C -= FLinearColor(0.1f, 0.1f, 0.1f, 0.1f);
	C *= B;
	C /= A;
	C /= 0.7f;
	Say(TEXT("all of them"), C);
	Say(TEXT("clamped"), (A * 3 - B).GetClamped());
	Say(TEXT("clamped to"), A.GetClamped(0.2f, 0.5f));
	Say(TEXT("near"), A.Equals(A + FLinearColor(0.00001f, 0, 0, 0)));
	Say(TEXT("far"), A.Equals(B, 0.1f));
	Say(TEXT("faded"), A.CopyWithNewOpacity(0.25f));
	Say(TEXT("apart"), FLinearColor::Dist(A, B));
	Say(TEXT("most"), A.GetMax());
	Say(TEXT("least"), A.GetMin());
	Say(TEXT("luminance"), A.GetLuminance());
	Say(TEXT("greyer"), A.Desaturate(0.4f));
	Say(TEXT("black"), FLinearColor(0.001f, 0, 0.001f).IsAlmostBlack());
	Say(TEXT("halfway"), FMath::Lerp(A, B, 0.35f));
	Say(TEXT("toward"), FMath::CInterpTo(A, B, 0.016f, 5));
	Say(TEXT("at once"), FMath::CInterpTo(A, B, 0.016f, 0));
	Say(TEXT("of a vector"), FLinearColor(FVector(1, 2, 3)));
	Say(TEXT("of a vector's four"), FLinearColor(FVector4(1, 2, 3, 4)));
	const FVector V(A);
	Say(TEXT("as a vector"), float(V.X + V.Y * 10 + V.Z * 100));
	Say(TEXT("text"), A.ToString());
	Say(TEXT("by a color of bytes"), A * FColor::Orange); // Which is made a linear one, as anywhere one goes
	Say(TEXT("beside one"), FLinearColor::Dist(A, FColor::Orange));
	C += FColor::Emerald;
	Say(TEXT("with one"), C);
}

void APainter::Hues()
{
	const FLinearColor All[] = { FLinearColor(0.8f, 0.3f, 0.1f), FLinearColor(0.2f, 0.9f, 0.4f), FLinearColor(0.1f, 0.2f, 0.7f), FLinearColor(0.9f, 0.1f, 0.8f), FLinearColor(0.5f, 0.5f, 0.5f), FLinearColor(0, 0, 0),
		FLinearColor(3, 1.5f, 0.2f) };
	for (const FLinearColor& One : All)
	{
		const FLinearColor Hsv = One.LinearRGBToHSV();
		Say(TEXT("as hue"), Hsv);
		Say(TEXT("and back"), Hsv.HSVToLinearRGB());
	}
	for (int32 Hue = -60; Hue < 480; Hue += 45) Say(TEXT("hue"), FLinearColor(Hue, 0.8f, 0.9f).HSVToLinearRGB());
	Say(TEXT("by its hue"), FLinearColor::LerpUsingHSV(All[0], All[3], 0.4f));
	Say(TEXT("the other way"), FLinearColor::LerpUsingHSV(All[3], All[0], 0.4f));
	Say(TEXT("between"), FLinearColor::LerpUsingHSV(All[1], All[2], 0.75f));
	Say(TEXT("of three bytes"), FLinearColor::MakeFromHSV8(200, 150, 220));
	for (const float Kelvin : { 800.0f, 2700.0f, 6500.0f, 12000.0f }) Say(TEXT("as warm"), FLinearColor::MakeFromColorTemperature(Kelvin));
	for (int32 i = 0; i < 5; i++) Say(TEXT("its own"), FLinearColor::IntToDistinctColor(i));
}

void APainter::Bytes()
{
	// Each byte's way to linear and back, and what's between and past them
	float Sum = 0, Powers = 0, Plain = 0;
	int32 Off = 0;
	for (int32 i = 0; i < 256; i++)
	{
		const FColor Is(i, 255 - i, i / 2, i);
		const FLinearColor Linear(Is);
		Sum += Linear.R + Linear.G * 3 + Linear.B * 5 + Linear.A;
		Powers += FLinearColor::FromPow22Color(Is).R;
		Plain += Is.ReinterpretAsLinear().G;
		if (Linear.ToFColor(true) != Is) Off++;
	}
	Say(TEXT("linear"), Sum);
	Say(TEXT("by 2.2"), Powers);
	Say(TEXT("plain"), Plain);
	Say(TEXT("bytes that come back others"), float(Off));
	int64 Mixed = 0;
	for (int32 i = -20; i < 1100; i++)
	{
		const FLinearColor Is(i * 0.001f, i * 0.0001f, i * 0.00001f, i * 0.001f);
		const FColor Shown = Is.ToFColorSRGB(), Round = Is.QuantizeRound(), Floor = Is.QuantizeFloor();
		Mixed = (Mixed * 31 + Shown.R + Shown.G * 256 + Shown.B * 65536 + Shown.A) % 1000000007;
		Mixed = (Mixed * 31 + Round.R + Floor.R * 256 + Round.A * 65536) % 1000000007;
	}
	Said.Add(FString::Printf(TEXT("all shown %lld"), Mixed));
	Say(TEXT("shown"), FLinearColor(0.5f, 0.01f, 2, 0.5f).ToFColor(true));
	Say(TEXT("as it is"), FLinearColor(0.5f, 0.01f, 2, 0.5f).ToFColor(false));
	Say(TEXT("seen"), FLinearColor::FromSRGBColor(FColor(200, 100, 50, 25)));
	const FLinearColor Turned = FColor(12, 34, 56);
	Say(TEXT("made one"), Turned);
	FColor Sum2(200, 100, 5, 1);
	Sum2 += FColor(100, 100, 100, 100);
	Say(TEXT("added"), Sum2);
	Say(TEXT("see-through"), FColor::Red.WithAlpha(64));
	Say(TEXT("hex"), FColor(1, 171, 255, 16).ToHex());
	Say(TEXT("text"), FColor(1, 171, 255, 16).ToString());
	for (const TCHAR* One : { TEXT("FF8000"), TEXT("#ff800040"), TEXT("1b3"), TEXT("#fff"), TEXT("12345"), TEXT("") }) Say(TEXT("of hex"), FColor::FromHex(One));
	Said.Add(FString::Printf(TEXT("packed %lld %lld %lld %lld"), int64(FColor(1, 2, 3, 250).ToPackedARGB()), int64(FColor(1, 2, 3, 4).ToPackedABGR()), int64(FColor(201, 2, 3, 4).ToPackedRGBA()), int64(FColor(1, 2, 3, 4).ToPackedBGRA())));
	Say(TEXT("unpacked"), FColor(0x80102030u));
	for (int32 i = 0; i <= 4; i++) Say(TEXT("red to green"), FColor::MakeRedToGreenColorFromScalar(i * 0.25f));
	Say(TEXT("as warm"), FColor::MakeFromColorTemperature(3000));
	Say(TEXT("a byte"), FColor::DequantizeUNorm8ToFloat(100));
}

// What Blueprint's nodes are
void APainter::Library()
{
	using K = UKismetMathLibrary;
	const FLinearColor A(0.1f, 0.7f, 0.3f, 0.9f), B(0.4f, 0.2f, 0.6f, 0.5f);
	Say(TEXT("made"), K::MakeColor(0.1f, 0.2f, 0.3f));
	Say(TEXT("halfway"), K::LinearColorLerp(A, B, 0.3f));
	Say(TEXT("by hue"), K::LinearColorLerpUsingHSV(A, B, 0.3f));
	Say(TEXT("toward"), K::CInterpTo(A, B, 0.016f, 3));
	Say(TEXT("picked"), K::SelectColor(A, B, false));
	Say(TEXT("of a hue"), K::HSVToRGB(120, 0.5f, 0.5f));
	Say(TEXT("hex"), K::ToHex_LinearColor(A));
	float R = 0, G = 0, Blue = 0, Alpha = 0;
	K::BreakColor(A, R, G, Blue, Alpha);
	Say(TEXT("broken"), R + G + Blue + Alpha);
	K::RGBToHSV(A, R, G, Blue, Alpha);
	Say(TEXT("its hue"), R);
	Say(TEXT("as bytes"), K::Conv_LinearColorToColor(A));
	Say(TEXT("as a vector"), float(K::Conv_LinearColorToVector(A).Y));
}
