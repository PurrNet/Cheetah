// Included by lower.c: Unreal's FTransform in the match, a USTRUCT with Unreal's own methods
// written as the C++ they are, so each is a function of the match only where the game calls it. An Actor's place is Purr's
// Transform, made one where it's asked for and set from one. What UKismetMathLibrary has of it is math_library.inc's.

static char transform_fields[] =
    "UENUM() enum class EAxis : uint8 { None, X, Y, Z };\n"
    "UENUM() enum class ELerpInterpolationMode : uint8 { QuatInterp, EulerInterp, DualQuatInterp };\n"
    "USTRUCT() struct FTransform { GENERATED_BODY()\n"
    "UPROPERTY() FQuat Rotation = FQuat::Identity; UPROPERTY() FVector Translation; UPROPERTY() FVector Scale3D = FVector(1);\n"
    "static const FTransform Identity = FTransform(FQuat::Identity, FVector(0), FVector(1));\n"
    "FTransform() = default;\n"
    "explicit FTransform(const FVector& At) : Translation(At) { }\n"
    "explicit FTransform(const FQuat& Turn) : Rotation(Turn) { }\n"
    "explicit FTransform(const FRotator& Turn) : Rotation(Turn.Quaternion()) { }\n"
    "FTransform(const FQuat& Turn, const FVector& At, const FVector& Scale = FVector(1)) : Rotation(Turn), Translation(At), Scale3D(Scale) { }\n"
    "FTransform(const FRotator& Turn, const FVector& At, const FVector& Scale = FVector(1)) : Rotation(Turn.Quaternion()), Translation(At), Scale3D(Scale) { }\n"
    "explicit FTransform(const FMatrix& M)\n"
    "{\n"
    "    const float Way = (M.GetScaledAxis(EAxis::X) | (M.GetScaledAxis(EAxis::Y) ^ M.GetScaledAxis(EAxis::Z))) < 0 ? -1.0f : 1.0f;\n"
    "    Rotation = FQuat::PurrAxes(M.GetUnitAxis(EAxis::X) * Way, M.GetUnitAxis(EAxis::Y), M.GetUnitAxis(EAxis::Z));\n"
    "    Translation = M.GetOrigin();\n"
    "    Scale3D = M.GetScaleVector() * FVector(Way, 1, 1);\n"
    "}\n"
    "FVector GetLocation() const { return Translation; }\n"
    "FVector GetTranslation() const { return Translation; }\n"
    "FQuat GetRotation() const { return Rotation; }\n"
    "FVector GetScale3D() const { return Scale3D; }\n"
    "FRotator Rotator() const { return Rotation.Rotator(); }\n"
    "void SetLocation(const FVector& At) { Translation = At; }\n"
    "void SetTranslation(const FVector& At) { Translation = At; }\n"
    "void SetRotation(const FQuat& Turn) { Rotation = Turn; }\n"
    "void SetScale3D(const FVector& Scale) { Scale3D = Scale; }\n"
    "void SetTranslationAndScale3D(const FVector& At, const FVector& Scale) { Translation = At; Scale3D = Scale; }\n"
    "void SetComponents(const FQuat& Turn, const FVector& At, const FVector& Scale) { Rotation = Turn; Translation = At; Scale3D = Scale; }\n"
    "void SetIdentity() { Rotation = FQuat::Identity; Translation = FVector(0); Scale3D = FVector(1); }\n"
    "void CopyTranslation(const FTransform& Other) { Translation = Other.Translation; }\n"
    "void CopyRotation(const FTransform& Other) { Rotation = Other.Rotation; }\n"
    "void CopyScale3D(const FTransform& Other) { Scale3D = Other.Scale3D; }\n"
    "void AddToTranslation(const FVector& By) { Translation += By; }\n"
    "void ScaleTranslation(const FVector& By) { Translation *= By; }\n"
    "void ScaleTranslation(float By) { Translation *= By; }\n"
    "void MultiplyScale3D(const FVector& By) { Scale3D *= By; }\n"
    "void RemoveScaling() { Scale3D = FVector(1); Rotation = Rotation.GetNormalized(); }\n"
    "void NormalizeRotation() { Rotation = Rotation.GetNormalized(); }\n"
    "void ConcatenateRotation(const FQuat& By) { Rotation = Rotation * By; }\n"
    "FTransform GetScaled(float By) const { return FTransform(Rotation, Translation, Scale3D * By); }\n"
    "FTransform GetScaled(const FVector& By) const { return FTransform(Rotation, Translation, Scale3D * By); }\n";

static char transform_ways[] =
    "float GetMaximumAxisScale() const { return Scale3D.GetAbsMax(); }\n"
    "float GetMinimumAxisScale() const { return Scale3D.GetAbsMin(); }\n"
    "float GetDeterminant() const { return Scale3D.X * Scale3D.Y * Scale3D.Z; }\n"
    "bool IsRotationNormalized() const { return Rotation.IsNormalized(); }\n"
    "static FVector GetSafeScaleReciprocal(const FVector& Scale, float Tolerance = 1.e-8f)\n"
    "{\n"
    "    return FVector(FMath::Abs(Scale.X) <= Tolerance ? 0 : 1 / Scale.X, FMath::Abs(Scale.Y) <= Tolerance ? 0 : 1 / Scale.Y, FMath::Abs(Scale.Z) <= Tolerance ? 0 : 1 / Scale.Z);\n"
    "}\n"
    "FVector TransformPosition(const FVector& At) const { return Rotation.RotateVector(Scale3D * At) + Translation; }\n"
    "FVector TransformPositionNoScale(const FVector& At) const { return Rotation.RotateVector(At) + Translation; }\n"
    "FVector TransformVector(const FVector& Way) const { return Rotation.RotateVector(Scale3D * Way); }\n"
    "FVector TransformVectorNoScale(const FVector& Way) const { return Rotation.RotateVector(Way); }\n"
    "FQuat TransformRotation(const FQuat& Turn) const { return Rotation * Turn; }\n"
    "FVector InverseTransformPosition(const FVector& At) const { return Rotation.UnrotateVector(At - Translation) * GetSafeScaleReciprocal(Scale3D); }\n"
    "FVector InverseTransformPositionNoScale(const FVector& At) const { return Rotation.UnrotateVector(At - Translation); }\n"
    "FVector InverseTransformVector(const FVector& Way) const { return Rotation.UnrotateVector(Way) * GetSafeScaleReciprocal(Scale3D); }\n"
    "FVector InverseTransformVectorNoScale(const FVector& Way) const { return Rotation.UnrotateVector(Way); }\n"
    "FQuat InverseTransformRotation(const FQuat& Turn) const { return Rotation.Inverse() * Turn; }\n"
    "FVector GetScaledAxis(EAxis Which) const { return TransformVector(FVector(Which == EAxis::X ? 1 : 0, Which == EAxis::Y ? 1 : 0, Which == EAxis::Z ? 1 : 0)); }\n"
    "FVector GetUnitAxis(EAxis Which) const { return TransformVectorNoScale(FVector(Which == EAxis::X ? 1 : 0, Which == EAxis::Y ? 1 : 0, Which == EAxis::Z ? 1 : 0)); }\n"
    // Two with a mirrored one among them aren't a turn and a scale: Unreal's go through a matrix, whose axes are these
    "static FQuat Mirrored(const FVector& X, const FVector& Y, const FVector& Z, const FVector& Scale)\n"
    "{\n"
    "    return FQuat::PurrAxes(X.GetSafeNormal() * FMath::Sign(Scale.X), Y.GetSafeNormal() * FMath::Sign(Scale.Y), Z.GetSafeNormal() * FMath::Sign(Scale.Z));\n"
    "}\n"
    "FTransform operator*(const FTransform& Other) const\n"
    "{\n"
    "    const FVector Scale = Scale3D * Other.Scale3D;\n"
    "    const bool bMirrors = Scale3D.GetMin() < 0 || Other.Scale3D.GetMin() < 0;\n"
    "    const FQuat Turn = bMirrors ? Mirrored(Other.TransformVector(TransformVector(FVector(1, 0, 0))), Other.TransformVector(TransformVector(FVector(0, 1, 0))),\n"
    "        Other.TransformVector(TransformVector(FVector(0, 0, 1))), Scale) : Other.Rotation * Rotation;\n"
    "    return FTransform(Turn, Other.TransformPosition(Translation), Scale);\n"
    "}\n"
    "void operator*=(const FTransform& Other) { *this = *this * Other; }\n"
    "FTransform operator*(const FQuat& Turn) const { return *this * FTransform(Turn); }\n"
    "FTransform GetRelativeTransform(const FTransform& Other) const\n"
    "{\n"
    "    const FVector Scale = Scale3D * GetSafeScaleReciprocal(Other.Scale3D);\n"
    "    const bool bMirrors = Scale3D.GetMin() < 0 || Other.Scale3D.GetMin() < 0;\n"
    "    const FQuat Turn = bMirrors ? Mirrored(Other.InverseTransformVector(TransformVector(FVector(1, 0, 0))), Other.InverseTransformVector(TransformVector(FVector(0, 1, 0))),\n"
    "        Other.InverseTransformVector(TransformVector(FVector(0, 0, 1))), Scale) : Other.Rotation.Inverse() * Rotation;\n"
    "    return FTransform(Turn, Other.InverseTransformPosition(Translation), Scale);\n"
    "}\n";

static char transform_sums[] =
    "FMatrix ToMatrixNoScale() const { return FMatrix(Rotation.GetAxisX(), Rotation.GetAxisY(), Rotation.GetAxisZ(), Translation); }\n"
    "FMatrix ToMatrixWithScale() const { return FMatrix(Rotation.GetAxisX() * Scale3D.X, Rotation.GetAxisY() * Scale3D.Y, Rotation.GetAxisZ() * Scale3D.Z, Translation); }\n"
    "void SetToRelativeTransform(const FTransform& Parent) { *this = GetRelativeTransform(Parent); }\n"
    "FTransform Inverse() const\n"
    "{\n"
    "    const FVector Scale = GetSafeScaleReciprocal(Scale3D);\n"
    "    return FTransform(Rotation.Inverse(), Rotation.UnrotateVector(Scale * -Translation), Scale);\n"
    "}\n"
    "bool Equals(const FTransform& Other, float Tolerance = 1.e-4f) const\n"
    "{\n"
    "    return Rotation.Equals(Other.Rotation, Tolerance) && Translation.Equals(Other.Translation, Tolerance) && Scale3D.Equals(Other.Scale3D, Tolerance);\n"
    "}\n"
    "bool EqualsNoScale(const FTransform& Other, float Tolerance = 1.e-4f) const { return Rotation.Equals(Other.Rotation, Tolerance) && Translation.Equals(Other.Translation, Tolerance); }\n"
    "bool RotationEquals(const FTransform& Other, float Tolerance = 1.e-4f) const { return Rotation.Equals(Other.Rotation, Tolerance); }\n"
    "bool TranslationEquals(const FTransform& Other, float Tolerance = 1.e-4f) const { return Translation.Equals(Other.Translation, Tolerance); }\n"
    "bool Scale3DEquals(const FTransform& Other, float Tolerance = 1.e-4f) const { return Scale3D.Equals(Other.Scale3D, Tolerance); }\n"
    "void Blend(const FTransform& From, const FTransform& To, float Alpha)\n"
    "{\n"
    "    if (FMath::Abs(Alpha) <= 0.00001f) *this = From; // Past the two it goes on, as Unreal's\n"
    "    else if (FMath::Abs(Alpha - 1) <= 0.00001f) *this = To;\n"
    "    else *this = FTransform(FQuat::FastLerp(From.Rotation, To.Rotation, Alpha).GetNormalized(), FMath::Lerp(From.Translation, To.Translation, Alpha), FMath::Lerp(From.Scale3D, To.Scale3D, Alpha));\n"
    "}\n"
    "void BlendWith(const FTransform& To, float Alpha) { Blend(*this, To, Alpha); }\n"
    "FString ToString() const\n"
    "{\n"
    "    const FRotator Turn = Rotator();\n"
    "    return FString::Printf(TEXT(\"%f,%f,%f|%f,%f,%f|%f,%f,%f\"), Translation.X, Translation.Y, Translation.Z, Turn.Pitch, Turn.Yaw, Turn.Roll, Scale3D.X, Scale3D.Y, Scale3D.Z);\n"
    "}\n"
    "FString ToHumanReadableString() const\n"
    "{\n"
    "    const FRotator Turn = Rotator();\n"
    "    return FString::Printf(TEXT(\"Rotation: Pitch %f Yaw %f Roll %f\\r\\nTranslation: %f %f %f\\r\\nScale3D: %f %f %f\\r\\n\"), Turn.Pitch, Turn.Yaw, Turn.Roll,\n"
    "        Translation.X, Translation.Y, Translation.Z, Scale3D.X, Scale3D.Y, Scale3D.Z);\n"
    "}\n"
    "};\n";

static char matrix_types[] =
    "USTRUCT() struct FMatrix { GENERATED_BODY()\n"
    "UPROPERTY() FVector AxisX = FVector(1, 0, 0); UPROPERTY() FVector AxisY = FVector(0, 1, 0); UPROPERTY() FVector AxisZ = FVector(0, 0, 1); UPROPERTY() FVector Origin;\n"
    "static const FMatrix Identity = FMatrix(FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1), FVector(0));\n"
    "FMatrix() = default;\n"
    "FMatrix(const FVector& InX, const FVector& InY, const FVector& InZ, const FVector& InW) : AxisX(InX), AxisY(InY), AxisZ(InZ), Origin(InW) { }\n"
    "FVector GetScaledAxis(EAxis Which) const { return Which == EAxis::X ? AxisX : Which == EAxis::Y ? AxisY : Which == EAxis::Z ? AxisZ : FVector(0); }\n"
    "FVector GetUnitAxis(EAxis Which) const { return GetScaledAxis(Which).GetSafeNormal(); }\n"
    "FVector GetOrigin() const { return Origin; }\n"
    "FVector GetScaleVector() const { return FVector(AxisX.Size(), AxisY.Size(), AxisZ.Size()); }\n"
    "FVector4 TransformVector(const FVector& V) const { return FVector4(AxisX * V.X + AxisY * V.Y + AxisZ * V.Z, 0); }\n"
    "FVector4 TransformPosition(const FVector& V) const { return FVector4(AxisX * V.X + AxisY * V.Y + AxisZ * V.Z + Origin, 1); }\n"
    "FQuat ToQuat() const { return FQuat::PurrAxes(AxisX, AxisY, AxisZ); }\n"
    "FRotator Rotator() const\n"
    "{\n"
    "    FRotator Turn = FRotator(FMath::RadiansToDegrees(FMath::Atan2(AxisX.Z, FMath::Sqrt(FMath::Square(AxisX.X) + FMath::Square(AxisX.Y)))), FMath::RadiansToDegrees(FMath::Atan2(AxisX.Y, AxisX.X)), 0);\n"
    "    const FVector Side = Turn.RotateVector(FVector(0, 1, 0));\n"
    "    Turn.Roll = FMath::RadiansToDegrees(FMath::Atan2(AxisZ | Side, AxisY | Side));\n"
    "    return Turn;\n"
    "}\n"
    "FMatrix operator*(const FMatrix& Other) const\n"
    "{\n"
    "    return FMatrix(FVector(Other.TransformVector(AxisX)), FVector(Other.TransformVector(AxisY)), FVector(Other.TransformVector(AxisZ)), FVector(Other.TransformPosition(Origin)));\n"
    "}\n"
    "void operator*=(const FMatrix& Other) { *this = *this * Other; }\n"
    "};\n";

static char matrix_makers[] =
    "USTRUCT() struct FRotationMatrix : public FMatrix { GENERATED_BODY()\n"
    "explicit FRotationMatrix(const FRotator& Turn) { const FQuat Q = Turn.Quaternion(); AxisX = Q.GetAxisX(); AxisY = Q.GetAxisY(); AxisZ = Q.GetAxisZ(); }\n"
    "static FMatrix Make(const FQuat& Turn) { return FMatrix(Turn.GetAxisX(), Turn.GetAxisY(), Turn.GetAxisZ(), FVector(0)); }\n"
    "static FMatrix Make(const FRotator& Turn) { return Make(Turn.Quaternion()); }\n"
    "static FVector NotAlong(const FVector& A) { return FMath::Abs(A.Z) < 1 - UE_KINDA_SMALL_NUMBER ? FVector(0, 0, 1) : FVector(1, 0, 0); }\n"
    "static FVector Beside(const FVector& A, const FVector& B) { return FMath::IsNearlyEqual(FMath::Abs(A | B), 1.0f, 1.e-6f) ? NotAlong(A) : B; }\n"
    "static FMatrix MakeFromX(const FVector& XAxis)\n"
    "{\n"
    "    const FVector A = XAxis.GetSafeNormal(), B = (NotAlong(A) ^ A).GetSafeNormal();\n"
    "    return FMatrix(A, B, A ^ B, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromY(const FVector& YAxis)\n"
    "{\n"
    "    const FVector A = YAxis.GetSafeNormal(), B = (NotAlong(A) ^ A).GetSafeNormal();\n"
    "    return FMatrix(A ^ B, A, B, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromZ(const FVector& ZAxis)\n"
    "{\n"
    "    const FVector A = ZAxis.GetSafeNormal(), B = (NotAlong(A) ^ A).GetSafeNormal();\n"
    "    return FMatrix(B, A ^ B, A, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromXY(const FVector& XAxis, const FVector& YAxis)\n"
    "{\n"
    "    const FVector A = XAxis.GetSafeNormal(), B = Beside(A, YAxis.GetSafeNormal()), Third = (A ^ B).GetSafeNormal();\n"
    "    return FMatrix(A, Third ^ A, Third, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromXZ(const FVector& XAxis, const FVector& ZAxis)\n"
    "{\n"
    "    const FVector A = XAxis.GetSafeNormal(), B = Beside(A, ZAxis.GetSafeNormal()), Third = (B ^ A).GetSafeNormal();\n"
    "    return FMatrix(A, Third, A ^ Third, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromYX(const FVector& YAxis, const FVector& XAxis)\n"
    "{\n"
    "    const FVector A = YAxis.GetSafeNormal(), B = Beside(A, XAxis.GetSafeNormal()), Third = (B ^ A).GetSafeNormal();\n"
    "    return FMatrix(A ^ Third, A, Third, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromYZ(const FVector& YAxis, const FVector& ZAxis)\n"
    "{\n"
    "    const FVector A = YAxis.GetSafeNormal(), B = Beside(A, ZAxis.GetSafeNormal()), Third = (A ^ B).GetSafeNormal();\n"
    "    return FMatrix(Third, A, Third ^ A, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromZX(const FVector& ZAxis, const FVector& XAxis)\n"
    "{\n"
    "    const FVector A = ZAxis.GetSafeNormal(), B = Beside(A, XAxis.GetSafeNormal()), Third = (A ^ B).GetSafeNormal();\n"
    "    return FMatrix(Third ^ A, Third, A, FVector(0));\n"
    "}\n"
    "static FMatrix MakeFromZY(const FVector& ZAxis, const FVector& YAxis)\n"
    "{\n"
    "    const FVector A = ZAxis.GetSafeNormal(), B = Beside(A, YAxis.GetSafeNormal()), Third = (B ^ A).GetSafeNormal();\n"
    "    return FMatrix(Third, A ^ Third, A, FVector(0));\n"
    "}\n"
    "};\n"
    "USTRUCT() struct FRotationTranslationMatrix : public FMatrix { GENERATED_BODY()\n"
    "FRotationTranslationMatrix(const FRotator& Turn, const FVector& At) { const FQuat Q = Turn.Quaternion(); AxisX = Q.GetAxisX(); AxisY = Q.GetAxisY(); AxisZ = Q.GetAxisZ(); Origin = At; }\n"
    "};\n";

static type *struct_type(decl *d);

static const type *transform_type(lowering *l)
{
    return struct_type(cpp_find(&l->prog, str_from("FTransform")));
}

// Purr's Transform, of an Actor's `place` on what it's attached to or of its own in the world, as an FTransform
static value transform_of(lowering *l, const char *at, const char *turn, const char *scale)
{
    decl *const d = cpp_find(&l->prog, str_from("FTransform"));
    use(l, d);
    return made(text("%s { Translation = %s, Rotation = %s, Scale3D = %s }", decl_name(l, d), at, turn, scale), transform_type(l));
}

// ...and an FTransform as the Transform of an Actor that's spawned. `v` may be asked for more than once
static char *spawned_place(lowering *l, value v, const loc at)
{
    if (!v.simple) {
        const char *name = text("purrTo%d", ++l->made);
        put(l, at, "%s %s = %s;", type_name(l, v.type, at), name, v.s);
        v.s = (char *)(uintptr_t)name;
    }
    return text("Transform { localPosition = %s.Translation, localRotation = %s.Rotation, localScale = %s.Scale3D }", v.s, v.s, v.s);
}

static bool is_transform(const type *t)
{
    return t->kind == K_STRUCT && str_eq_c(t->of->name, "FTransform");
}

static void matrix_note(lowering *l)
{
    NOTE(l, "an FMatrix has GetOrigin, GetScaledAxis, GetUnitAxis, GetScaleVector, TransformPosition, TransformVector, Rotator, ToQuat and *: "
        "its axes are read with GetScaledAxis(EAxis::X), not from M");
}

// The FMatrix a `t` is, or has in it, which the match works with and doesn't keep: NULL for none
static const type *matrix_in(const type *t)
{
    if (t->kind == K_LIST || t->kind == K_MAP) return matrix_in(t->item);
    return t->kind == K_STRUCT && (str_eq_c(t->of->name, "FMatrix") || str_eq_c(t->of->base, "FMatrix")) ? t : NULL;
}
