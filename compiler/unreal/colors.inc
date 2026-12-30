// Included by lower.c: Unreal's FLinearColor and FColor in the match, as USTRUCTs with Unreal's own
// methods written as the C++ they are, so each is a function of the match only where the game calls it. The tables are those of
// Unreal's Color.h and Color.cpp, and a method gives the bits Unreal's gives.

static char color_fields[] =
    "USTRUCT() struct FLinearColor { GENERATED_BODY()\n"
    "UPROPERTY() float R = 0; UPROPERTY() float G = 0; UPROPERTY() float B = 0; UPROPERTY() float A = 0;\n"
    "static const FLinearColor White = FLinearColor(1, 1, 1);\n"
    "static const FLinearColor Gray = FLinearColor(0.5f, 0.5f, 0.5f);\n"
    "static const FLinearColor Black = FLinearColor(0, 0, 0);\n"
    "static const FLinearColor Transparent = FLinearColor(0, 0, 0, 0);\n"
    "static const FLinearColor Red = FLinearColor(1, 0, 0);\n"
    "static const FLinearColor Green = FLinearColor(0, 1, 0);\n"
    "static const FLinearColor Blue = FLinearColor(0, 0, 1);\n"
    "static const FLinearColor Yellow = FLinearColor(1, 1, 0);\n"
    "FLinearColor() = default;\n"
    "FLinearColor(float InR, float InG, float InB, float InA = 1) : R(InR), G(InG), B(InB), A(InA) { }\n"
    "explicit FLinearColor(const FVector& V) : R(V.X), G(V.Y), B(V.Z), A(1) { }\n"
    "explicit FLinearColor(const FVector4& V) : R(V.X), G(V.Y), B(V.Z), A(V.W) { }\n"
    "FLinearColor(const FColor& Color) : R(FColor::PurrLinear[Color.R]), G(FColor::PurrLinear[Color.G]), B(FColor::PurrLinear[Color.B]), A(float(Color.A) * 0.003921569f) { }\n"
    "static FLinearColor FromSRGBColor(const FColor& Color) { return FLinearColor(Color); }\n"
    "static FLinearColor FromPow22Color(const FColor& Color) { return FLinearColor(FColor::PurrPower[Color.R], FColor::PurrPower[Color.G], FColor::PurrPower[Color.B], float(Color.A) * 0.003921569f); }\n"
    "FLinearColor operator+(const FLinearColor& Other) const { return FLinearColor(R + Other.R, G + Other.G, B + Other.B, A + Other.A); }\n"
    "FLinearColor operator-(const FLinearColor& Other) const { return FLinearColor(R - Other.R, G - Other.G, B - Other.B, A - Other.A); }\n"
    "FLinearColor operator*(const FLinearColor& Other) const { return FLinearColor(R * Other.R, G * Other.G, B * Other.B, A * Other.A); }\n"
    "FLinearColor operator/(const FLinearColor& Other) const { return FLinearColor(R / Other.R, G / Other.G, B / Other.B, A / Other.A); }\n"
    "FLinearColor operator*(float By) const { return FLinearColor(R * By, G * By, B * By, A * By); }\n"
    "FLinearColor operator/(float By) const { const float Part = 1.0f / By; return FLinearColor(R * Part, G * Part, B * Part, A * Part); }\n"
    "void operator+=(const FLinearColor& Other) { *this = *this + Other; }\n"
    "void operator-=(const FLinearColor& Other) { *this = *this - Other; }\n"
    "void operator*=(const FLinearColor& Other) { *this = *this * Other; }\n"
    "void operator/=(const FLinearColor& Other) { *this = *this / Other; }\n"
    "void operator*=(float By) { *this = *this * By; }\n"
    "void operator/=(float By) { *this = *this / By; }\n"
    "bool operator==(const FLinearColor& Other) const { return R == Other.R && G == Other.G && B == Other.B && A == Other.A; }\n"
    "bool operator!=(const FLinearColor& Other) const { return R != Other.R || G != Other.G || B != Other.B || A != Other.A; }\n"
    "bool Equals(const FLinearColor& Other, float Tolerance = 1.e-4f) const\n"
    "{\n"
    "    return FMath::Abs(R - Other.R) < Tolerance && FMath::Abs(G - Other.G) < Tolerance && FMath::Abs(B - Other.B) < Tolerance && FMath::Abs(A - Other.A) < Tolerance;\n"
    "}\n"
    "FLinearColor GetClamped(float Min = 0.0f, float Max = 1.0f) const { return FLinearColor(FMath::Clamp(R, Min, Max), FMath::Clamp(G, Min, Max), FMath::Clamp(B, Min, Max), FMath::Clamp(A, Min, Max)); }\n"
    "FLinearColor CopyWithNewOpacity(float Opacity) const { return FLinearColor(R, G, B, Opacity); }\n"
    "float GetMax() const { return FMath::Max(FMath::Max(FMath::Max(R, G), B), A); }\n"
    "float GetMin() const { return FMath::Min(FMath::Min(FMath::Min(R, G), B), A); }\n"
    "bool IsAlmostBlack() const { return R * R < 0.00001f && G * G < 0.00001f && B * B < 0.00001f; }\n"
    "float GetLuminance() const { return R * 0.212639f + G * 0.71516865f + B * 0.07219232f; }\n"
    "FLinearColor Desaturate(float By) const { const float Grey = GetLuminance(); return PurrLerp(*this, FLinearColor(Grey, Grey, Grey, 0), By); }\n"
    "static float Dist(const FLinearColor& V1, const FLinearColor& V2)\n"
    "{\n"
    "    return FMath::Sqrt(FMath::Square(V2.R - V1.R) + FMath::Square(V2.G - V1.G) + FMath::Square(V2.B - V1.B) + FMath::Square(V2.A - V1.A));\n"
    "}\n";

static char color_ways[] =
    "FLinearColor LinearRGBToHSV() const\n"
    "{\n"
    "    const float Least = FMath::Min3(R, G, B), Most = FMath::Max3(R, G, B), Range = Most - Least;\n"
    "    if (Most <= 0) return FLinearColor(0, 0, 0, A);\n"
    "    const float Hue = Most == Least ? 0.0f : Most == R ? FMath::Fmod((G - B) / Range * 60.0f + 360.0f, 360.0f) : Most == G ? (B - R) / Range * 60.0f + 120.0f : (R - G) / Range * 60.0f + 240.0f;\n"
    "    return FLinearColor(Hue, Range / Most, Most, A);\n"
    "}\n"
    "FLinearColor HSVToLinearRGB() const\n"
    "{\n"
    "    float Hue = FMath::Fmod(R, 360.0f);\n"
    "    if (Hue < 0) Hue += 360.0f;\n"
    "    const float Saturation = FMath::Clamp(G, 0.0f, 1.0f), Sixth = Hue / 60.0f;\n"
    "    const int32 Which = FMath::TruncToInt(Sixth);\n"
    "    const float Past = Sixth - float(Which), Low = B * (1.0f - Saturation), Falls = B * (1.0f - Past * Saturation), Rises = B * (1.0f - (1.0f - Past) * Saturation);\n"
    "    switch (Which % 6)\n"
    "    {\n"
    "    case 0: return FLinearColor(B, Rises, Low, A);\n"
    "    case 1: return FLinearColor(Falls, B, Low, A);\n"
    "    case 2: return FLinearColor(Low, B, Rises, A);\n"
    "    case 3: return FLinearColor(Low, Falls, B, A);\n"
    "    case 4: return FLinearColor(Rises, Low, B, A);\n"
    "    default: return FLinearColor(B, Low, Falls, A);\n"
    "    }\n"
    "}\n"
    "static FLinearColor MakeFromHSV8(uint8 H, uint8 S, uint8 V) { return FLinearColor(float(H) * 1.40625f, float(S) / 255.0f, float(V) / 255.0f).HSVToLinearRGB(); }\n"
    "static FLinearColor IntToDistinctColor(int32 Seed, float Saturation = 1.0f, float Value = 1.0f, float HueRotation = 180.0f)\n"
    "{\n"
    "    return FLinearColor(float(Seed) * 1.618034f * HueRotation, Saturation, Value).HSVToLinearRGB();\n"
    "}\n"
    "static FLinearColor LerpUsingHSV(const FLinearColor& From, const FLinearColor& To, float Progress)\n"
    "{\n"
    "    const FLinearColor Old = From.LinearRGBToHSV(), New = To.LinearRGBToHSV();\n"
    "    float OldHue = Old.R, NewHue = New.R;\n"
    "    if (FMath::Abs(OldHue - NewHue) > 180.0f)\n"
    "    {\n"
    "        if (NewHue > OldHue) OldHue += 360.0f;\n"
    "        else NewHue += 360.0f;\n"
    "    }\n"
    "    float Hue = FMath::Fmod(FMath::Lerp(OldHue, NewHue, Progress), 360.0f);\n"
    "    if (Hue < 0) Hue += 360.0f;\n"
    "    FLinearColor Is = FLinearColor(Hue, FMath::Lerp(Old.G, New.G, Progress), FMath::Lerp(Old.B, New.B, Progress)).HSVToLinearRGB();\n"
    "    Is.A = FMath::Lerp(From.A, To.A, Progress);\n"
    "    return Is;\n"
    "}\n"
    "static FLinearColor MakeFromColorTemperature(float Temp)\n"
    "{\n"
    "    const float T = FMath::Clamp(Temp, 1000.0f, 15000.0f);\n"
    "    const float U = (0.860117757f + 1.54118254e-4f * T + 1.28641212e-7f * T * T) / (1.0f + 8.42420235e-4f * T + 7.08145163e-7f * T * T);\n"
    "    const float V = (0.317398726f + 4.22806245e-5f * T + 4.20481691e-8f * T * T) / (1.0f - 2.89741816e-5f * T + 1.61456053e-7f * T * T);\n"
    "    const float AtX = 3.0f * U / (2.0f * U - 8.0f * V + 4.0f), AtY = 2.0f * V / (2.0f * U - 8.0f * V + 4.0f), AtZ = 1.0f - AtX - AtY;\n"
    "    const float X = 1.0f / AtY * AtX, Z = 1.0f / AtY * AtZ;\n"
    "    return FLinearColor(FMath::Max(0.0f, 3.2404542f * X + -1.5371385f + -0.4985314f * Z), FMath::Max(0.0f, -0.9692660f * X + 1.8760108f + 0.0415560f * Z),\n"
    "        FMath::Max(0.0f, 0.0556434f * X + -0.2040259f + 1.0572252f * Z));\n"
    "}\n";

static char color_turns[] =
    "FColor QuantizeRound() const { return FColor(FColor::QuantizeUNormFloatTo8(R), FColor::QuantizeUNormFloatTo8(G), FColor::QuantizeUNormFloatTo8(B), FColor::QuantizeUNormFloatTo8(A)); }\n"
    "FColor QuantizeFloor() const { return FColor(uint8(Clamp01NansTo0(R) * 255.0f), uint8(Clamp01NansTo0(G) * 255.0f), uint8(Clamp01NansTo0(B) * 255.0f), uint8(Clamp01NansTo0(A) * 255.0f)); }\n"
    "FColor ToFColorSRGB() const { return FColor(FColor::PurrGamma(R), FColor::PurrGamma(G), FColor::PurrGamma(B), FColor::QuantizeUNormFloatTo8(A)); }\n"
    "FColor ToFColor(bool bSRGB) const { return bSRGB ? ToFColorSRGB() : QuantizeRound(); }\n"
    "static float Clamp01NansTo0(float Value) { const float Low = Value > 0 ? Value : 0.0f; return Low < 1 ? Low : 1.0f; }\n"
    "explicit operator FVector() const { return FVector(R, G, B); }\n"
    "explicit operator FVector4() const { return FVector4(R, G, B, A); }\n"
    "FString ToString() const { return FString::Printf(TEXT(\"(R=%f,G=%f,B=%f,A=%f)\"), R, G, B, A); }\n"
    "static FLinearColor PurrLerp(const FLinearColor& From, const FLinearColor& To, float Alpha) { return From + (To - From) * Alpha; }\n"
    "static FLinearColor PurrInterpTo(const FLinearColor& Is, const FLinearColor& To, float DeltaTime, float Speed)\n"
    "{\n"
    "    if (Speed <= 0 || Dist(To, Is) < 1.e-4f) return To;\n"
    "    return Is + (To - Is) * FMath::Clamp(DeltaTime * Speed, 0.0f, 1.0f);\n"
    "}\n"
    "};\n";

static char byte_colors[] =
    "USTRUCT() struct FColor { GENERATED_BODY()\n"
    "UPROPERTY() uint8 B = 0; UPROPERTY() uint8 G = 0; UPROPERTY() uint8 R = 0; UPROPERTY() uint8 A = 0;\n"
    "static const FColor White = FColor(255, 255, 255);\n"
    "static const FColor Black = FColor(0, 0, 0);\n"
    "static const FColor Red = FColor(255, 0, 0);\n"
    "static const FColor Green = FColor(0, 255, 0);\n"
    "static const FColor Blue = FColor(0, 0, 255);\n"
    "static const FColor Yellow = FColor(255, 255, 0);\n"
    "static const FColor Cyan = FColor(0, 255, 255);\n"
    "static const FColor Magenta = FColor(255, 0, 255);\n"
    "static const FColor Orange = FColor(243, 156, 18);\n"
    "static const FColor Purple = FColor(169, 7, 228);\n"
    "static const FColor Turquoise = FColor(26, 188, 156);\n"
    "static const FColor Silver = FColor(189, 195, 199);\n"
    "static const FColor Emerald = FColor(46, 204, 113);\n"
    "static const FColor Transparent = FColor(0, 0, 0, 0);\n"
    "FColor() = default;\n"
    "FColor(uint8 InR, uint8 InG, uint8 InB, uint8 InA = 255) : B(InB), G(InG), R(InR), A(InA) { }\n"
    "explicit FColor(int64 Bits) : B(uint8(Bits & 255)), G(uint8(Bits >> 8 & 255)), R(uint8(Bits >> 16 & 255)), A(uint8(Bits >> 24 & 255)) { }\n"
    "bool operator==(const FColor& Other) const { return R == Other.R && G == Other.G && B == Other.B && A == Other.A; }\n"
    "bool operator!=(const FColor& Other) const { return R != Other.R || G != Other.G || B != Other.B || A != Other.A; }\n"
    "void operator+=(const FColor& Other)\n"
    "{\n"
    "    R = uint8(FMath::Min(int32(R) + int32(Other.R), 255));\n"
    "    G = uint8(FMath::Min(int32(G) + int32(Other.G), 255));\n"
    "    B = uint8(FMath::Min(int32(B) + int32(Other.B), 255));\n"
    "    A = uint8(FMath::Min(int32(A) + int32(Other.A), 255));\n"
    "}\n"
    "FColor WithAlpha(uint8 Alpha) const { return FColor(R, G, B, Alpha); }\n"
    "FLinearColor ReinterpretAsLinear() const { return FLinearColor(float(R) * 0.003921569f, float(G) * 0.003921569f, float(B) * 0.003921569f, float(A) * 0.003921569f); }\n"
    "int64 DWColor() const { return ToPackedARGB(); }\n"
    "int64 ToPackedARGB() const { return int64(A) << 24 | int64(R) << 16 | int64(G) << 8 | int64(B); }\n"
    "int64 ToPackedABGR() const { return int64(A) << 24 | int64(B) << 16 | int64(G) << 8 | int64(R); }\n"
    "int64 ToPackedRGBA() const { return int64(R) << 24 | int64(G) << 16 | int64(B) << 8 | int64(A); }\n"
    "int64 ToPackedBGRA() const { return int64(B) << 24 | int64(G) << 16 | int64(R) << 8 | int64(A); }\n"
    "static uint8 QuantizeUNormFloatTo8(float Value) { return uint8(0.5f + FLinearColor::Clamp01NansTo0(Value) * 255.0f); }\n"
    "static float DequantizeUNorm8ToFloat(int32 Value) { return float(Value) * 0.003921569f; }\n"
    "static FColor MakeRedToGreenColorFromScalar(float Scalar)\n"
    "{\n"
    "    return FColor(uint8(FMath::TruncToInt(255 * FMath::Clamp((1.0f - Scalar) / 0.5f, 0.0f, 1.0f))), uint8(FMath::TruncToInt(255 * FMath::Clamp(Scalar / 0.5f, 0.0f, 1.0f))), 0);\n"
    "}\n"
    "static FColor MakeFromColorTemperature(float Temp) { return FLinearColor::MakeFromColorTemperature(Temp).ToFColor(true); }\n"
    "FString ToHex() const { return FString::Printf(TEXT(\"%02X%02X%02X%02X\"), int32(R), int32(G), int32(B), int32(A)); }\n"
    "FString ToString() const { return FString::Printf(TEXT(\"(R=%d,G=%d,B=%d,A=%d)\"), int32(R), int32(G), int32(B), int32(A)); }\n"
    "static int32 PurrDigit(const FString& Text, int32 At)\n"
    "{\n"
    "    const FString Digits = TEXT(\"0123456789ABCDEF\");\n"
    "    const int32 Is = Digits.Find(Text.Mid(At, 1));\n"
    "    return Is < 0 ? 0 : Is;\n"
    "}\n"
    "static FColor FromHex(const FString& HexString)\n"
    "{\n"
    "    const int32 First = HexString.StartsWith(TEXT(\"#\")) ? 1 : 0, Digits = HexString.Len() - First;\n"
    "    if (Digits == 3) return FColor(uint8(PurrDigit(HexString, First) * 17), uint8(PurrDigit(HexString, First + 1) * 17), uint8(PurrDigit(HexString, First + 2) * 17), 255);\n"
    "    if (Digits != 6 && Digits != 8) return FColor(0, 0, 0, 0);\n"
    "    return FColor(uint8(PurrDigit(HexString, First) * 16 + PurrDigit(HexString, First + 1)), uint8(PurrDigit(HexString, First + 2) * 16 + PurrDigit(HexString, First + 3)),\n"
    "        uint8(PurrDigit(HexString, First + 4) * 16 + PurrDigit(HexString, First + 5)), Digits == 8 ? uint8(PurrDigit(HexString, First + 6) * 16 + PurrDigit(HexString, First + 7)) : 255);\n"
    "}\n";

static char color_gamma[] =
    "// Unreal's own way to sRGB and its table: the octave and the top 3 bits of what's between two powers of two say which part of\n"
    "// the curve it's on, and the 8 below them how far along. Nothing of it rounds, so it's the same as from the number's bits\n"
    "static uint8 PurrGamma(float Value)\n"
    "{\n"
    "    const float Is = FMath::Min(Value > 0.0001220703125f ? Value : 0.0001220703125f, 0.99999994f) * 8192.0f;\n"
    "    int32 Octave = 0;\n"
    "    for (int32 Whole = FMath::TruncToInt(Is); Whole > 1; Whole /= 2) Octave++;\n"
    "    const int32 Past = FMath::TruncToInt((Is / float(1 << Octave) - 1.0f) * 2048.0f);\n"
    "    const int32 Part = PurrCurve[Octave * 8 + Past / 256];\n"
    "    return uint8(((Part >> 16) * 512 + (Part & 65535) * (Past % 256)) >> 16);\n"
    "}\n"
    "static const TArray<int32> PurrCurve = {"
    "7536653, 7995405, 8388621, 8847373, 9240589, 9699341, 10092557, 10551309, 10944538, 11796506, 12648474, 13500442, "
    "14286874, 15138842, 15990810, 16842778, 17694771, 19398707, 21037107, 22741043, 24444979, 26148915, 27787315, 29491251, "
    "31195239, 34537575, 37945447, 41287783, 44695655, 48037991, 51445863, 54788199, 58196174, 64946382, 71696590, 78446798, "
    "85197006, 91947205, 98369724, 104530101, 110559576, 121766210, 132317488, 142278944, 151716114, 160694534, 169279740, 177537266, "
    "185532875, 200540590, 214630805, 227869056, 240517486, 252510558, 263979344, 274923843, 285672036, 305660478, 324469277, 342229505, "
    "359006697, 374997459, 390332864, 405012911, 419300145, 446038782, 471139026, 494797485, 517210765, 538575472, 559022678, 578617920, "
    "597623875, 633340926, 666829764, 698418066, 728367975, 756876097, 784204575, 810353408, 835782064, 883426645, 928122119, 970261701, "
    "1010238603, 1048314968, 1084752938, 1119683585, 1153566616, 1217267486, 1276905142, 1333134941, 1386546704, 1437337036, 1485964687, 1532560729, "
    "1577847331, 1662781824, 1742407926, 1817512063, 1888749592, 1956644797, 2021459820, 2083718947"
    "};\n";

// sRGB to linear, by the byte
static char color_linear[] =
    "static const TArray<float> PurrLinear = {"
    "0, 0.000303527, 0.000607054, 0.000910581, 0.001214108, 0.001517635, 0.001821162, 0.0021246888, 0.002428216, 0.0027317428, 0.00303527, 0.0033465356, 0.0036765072, 0.004024717, "
    "0.004391442, 0.0047769533, 0.0051815165, 0.005605391, 0.006048833, 0.0065120906, 0.00699541, 0.0074990317, 0.008023193, 0.008568126, 0.009134059, 0.009721217, 0.010329823, 0.010960094, "
    "0.011612245, 0.012286488, 0.0129830325, 0.013702082, 0.014443844, 0.015208514, 0.015996292, 0.016807375, 0.017641954, 0.01850022, 0.019382361, 0.020288562, 0.02121901, 0.022173885, "
    "0.023153367, 0.024157632, 0.02518686, 0.026241222, 0.027320892, 0.02842604, 0.029556833, 0.030713443, 0.031896032, 0.033104766, 0.034339808, 0.035601314, 0.03688945, 0.038204372, "
    "0.039546236, 0.040915195, 0.04231141, 0.043735027, 0.045186203, 0.046665087, 0.048171822, 0.049706567, 0.051269457, 0.052860647, 0.054480277, 0.05612849, 0.05780543, 0.059511237, "
    "0.061246052, 0.063010015, 0.064803265, 0.06662594, 0.06847817, 0.070360094, 0.072271846, 0.074213564, 0.07618538, 0.07818742, 0.08021982, 0.08228271, 0.08437621, 0.08650046, "
    "0.08865558, 0.09084171, 0.09305896, 0.09530747, 0.09758735, 0.099898726, 0.10224173, 0.104616486, 0.107023105, 0.10946171, 0.11193243, 0.114435375, 0.116970666, 0.11953843, "
    "0.12213877, 0.12477182, 0.12743768, 0.13013647, 0.13286832, 0.13563333, 0.13843161, 0.14126329, 0.14412847, 0.14702727, 0.14995979, 0.15292615, 0.15592647, 0.15896083, "
    "0.16202937, 0.1651322, 0.1682694, 0.1714411, 0.1746474, 0.17788841, 0.18116425, 0.18447499, 0.18782078, 0.19120169, 0.19461782, 0.19806932, 0.20155625, 0.20507874, "
    "0.20863687, 0.21223076, 0.2158605, 0.2195262, 0.22322796, 0.22696587, 0.23074004, 0.23455058, 0.23839757, 0.24228112, 0.24620132, 0.25015828, 0.2541521, 0.25818285, "
    "0.26225066, 0.2663556, 0.2704978, 0.2746773, 0.27889428, 0.28314874, 0.28744084, 0.29177064, 0.29613826, 0.30054379, 0.3049873, 0.30946892, 0.31398872, 0.31854677, "
    "0.3231432, 0.3277781, 0.33245152, 0.33716363, 0.34191442, 0.34670407, 0.3515326, 0.35640013, 0.3613068, 0.3662526, 0.37123767, 0.37626213, 0.38132602, 0.38642943, "
    "0.39157248, 0.39675522, 0.40197778, 0.4072402, 0.4125426, 0.41788507, 0.42326766, 0.4286905, 0.43415365, 0.43965718, 0.4452012, 0.4507858, 0.45641103, 0.462077, "
    "0.4677838, 0.47353148, 0.47932017, 0.48514995, 0.49102086, 0.49693298, 0.5028865, 0.50888133, 0.5149177, 0.52099556, 0.5271151, 0.5332764, 0.5394795, 0.54572445, "
    "0.5520114, 0.5583404, 0.5647115, 0.57112485, 0.57758045, 0.58407843, 0.59061885, 0.59720176, 0.60382736, 0.61049557, 0.6172066, 0.6239604, 0.63075715, 0.63759685, "
    "0.6444797, 0.65140563, 0.6583748, 0.6653873, 0.67244315, 0.6795425, 0.6866853, 0.69387174, 0.7011019, 0.70837575, 0.7156935, 0.7230551, 0.73046076, 0.7379104, "
    "0.7454042, 0.7529422, 0.7605245, 0.76815116, 0.7758222, 0.7835378, 0.7912979, 0.7991027, 0.80695224, 0.8148466, 0.82278574, 0.8307699, 0.838799, 0.8468732, "
    "0.8549926, 0.8631572, 0.8713671, 0.8796224, 0.8879231, 0.8962693, 0.9046612, 0.91309863, 0.92158186, 0.9301109, 0.9386857, 0.9473065, 0.9559733, 0.9646862, "
    "0.9734453, 0.9822506, 0.9911021, 1"
    "};\n";

// ...and what a gamma of 2.2 is
static char color_power[] =
    "static const TArray<float> PurrPower = {"
    "0, 5.077052e-06, 2.3328004e-05, 5.6921766e-05, 0.00010718736, 0.00017512398, 0.00026154376, 0.00036713626, 0.0004925038, 0.00063818286, 0.0008046585, 0.0009923743, 0.0012017395, 0.0014331345, "
    "0.0016869153, 0.001963416, 0.0022629532, 0.0025858255, 0.0029323183, 0.0033027031, 0.0036972396, 0.004116177, 0.004559755, 0.0050282036, 0.005521745, 0.0060405936, 0.0065849572, 0.007155037, "
    "0.0077510276, 0.008373118, 0.009021492, 0.009696329, 0.010397802, 0.011126082, 0.011881335, 0.01266372, 0.013473397, 0.014310519, 0.015175238, 0.0160677, 0.016988052, 0.017936433, "
    "0.018912984, 0.019917838, 0.020951131, 0.022012996, 0.023103556, 0.024222942, 0.025371278, 0.026548684, 0.02775528, 0.028991187, 0.03025652, 0.03155139, 0.032875918, 0.034230206, "
    "0.03561437, 0.037028514, 0.038472746, 0.03994717, 0.04145189, 0.04298701, 0.044552628, 0.046148844, 0.047775753, 0.04943346, 0.05112205, 0.052841626, 0.054592278, 0.0563741, "
    "0.05818718, 0.060031608, 0.061907474, 0.06381487, 0.06575388, 0.06772459, 0.069727086, 0.07176145, 0.073827766, 0.07592612, 0.07805659, 0.08021926, 0.0824142, 0.08464151, "
    "0.086901255, 0.08919351, 0.09151835, 0.09387587, 0.09626612, 0.0986892, 0.10114516, 0.1036341, 0.106156066, 0.10871115, 0.11129942, 0.113920934, 0.11657578, 0.119264014, "
    "0.12198571, 0.12474094, 0.12752979, 0.13035227, 0.13320851, 0.13609855, 0.13902245, 0.14198029, 0.14497213, 0.14799802, 0.15105805, 0.15415226, 0.15728073, 0.16044351, "
    "0.16364068, 0.16687228, 0.17013837, 0.17343904, 0.17677432, 0.1801443, 0.183549, 0.1869885, 0.19046287, 0.19397217, 0.19751643, 0.20109573, 0.20471013, 0.20835966, "
    "0.2120444, 0.2157644, 0.21951972, 0.22331041, 0.22713652, 0.23099813, 0.23489526, 0.23882799, 0.24279635, 0.24680042, 0.25084025, 0.25491586, 0.25902733, 0.2631747, "
    "0.26735806, 0.27157742, 0.27583283, 0.28012437, 0.28445205, 0.28881598, 0.29321614, 0.29765263, 0.30212548, 0.30663475, 0.3111805, 0.31576276, 0.32038155, 0.32503697, "
    "0.32972902, 0.3344578, 0.33922333, 0.34402567, 0.34886482, 0.3537409, 0.3586539, 0.3636039, 0.36859092, 0.37361503, 0.37867627, 0.38377464, 0.38891026, 0.3940831, "
    "0.3992933, 0.40454084, 0.40982574, 0.41514808, 0.42050794, 0.4259053, 0.43134022, 0.43681276, 0.44232294, 0.44787085, 0.45345646, 0.4590799, 0.46474114, 0.47044024, "
    "0.47617728, 0.48195225, 0.4877652, 0.4936162, 0.49950528, 0.5054325, 0.51139784, 0.5174014, 0.52344316, 0.5295232, 0.5356416, 0.54179835, 0.5479935, 0.5542271, "
    "0.56049913, 0.5668097, 0.57315886, 0.57954663, 0.58597296, 0.59243804, 0.5989418, 0.6054843, 0.6120656, 0.6186857, 0.6253447, 0.63204265, 0.63877946, 0.64555526, "
    "0.6523701, 0.659224, 0.66611695, 0.6730491, 0.68002033, 0.6870308, 0.69408053, 0.7011695, 0.7082978, 0.7154654, 0.72267246, 0.7299189, 0.7372048, 0.7445302, "
    "0.75189507, 0.7592996, 0.7667436, 0.7742273, 0.7817507, 0.78931373, 0.79691654, 0.8045591, 0.8122415, 0.8199637, 0.82772577, 0.8355278, 0.8433697, 0.85125166, "
    "0.8591736, 0.8671355, 0.87513757, 0.8831797, 0.89126205, 0.8993845, 0.9075472, 0.91575015, 0.92399335, 0.93227684, 0.9406007, 0.94896495, 0.95736957, 0.96581465, "
    "0.9743002, 0.98282623, 0.99139285, 1"
    "};\n"
    "};\n"
    "inline FLinearColor operator*(float Scalar, const FLinearColor& Color) { return Color * Scalar; }\n";

// A FLinearColor is Purr's Color, so a .purr file's and the project's own are one: its R is r, and its methods are Unreal's
static void color_is_purrs(lowering *l)
{
    static const char *const channels[] = {"r", "g", "b", "a"};
    decl *const d = cpp_find(&l->prog, str_from("FLinearColor"));
    cpp_parse_decl(&l->prog, d);
    d->plain_purr = "Color";
    for (int i = 0, at = 0; i < d->fields.count && at < 4; i++)
        if (!d->fields.items[i].constant) d->fields.items[i].purr = channels[at++];
}

static const type *color_type(lowering *l)
{
    return struct_type(cpp_find(&l->prog, str_from("FLinearColor")));
}

// FMath::Lerp and FMath::CInterpTo of two colors, `first` being the one already written: PurrLerp and PurrInterpTo above. False
// where it's no color
static bool color_sum(lowering *l, const expr *call, const char *name, const value first, value *gives)
{
    if (first.type->kind != K_STRUCT || !str_eq_c(first.type->name, "FLinearColor")) return false;
    decl *const d = cpp_find(&l->prog, str_from("FLinearColor"));
    const methods all = methods_named(l, d, str_from(name));
    method *const m = all.items[0];
    settle_params(m);
    use(l, d);
    value given[4] = {first};
    for (int i = 1; i < m->params.count; i++) {
        given[i] = lower_for(l, call->args.items[i], m->params.items[i].type);
        if (given[i].type->kind == K_BAD) {
            *gives = lost(l);
            return true;
        }
    }
    *gives = run_function(l, call->at, false, m, NULL, given, (const expr *const *)call->args.items);
    return true;
}
