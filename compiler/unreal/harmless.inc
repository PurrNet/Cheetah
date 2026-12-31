// Included by effects.inc. The calls of Unreal's, and of the plugin's, that do nothing but work a value out from what they're given: by
// the class that has them and their name, those of no class first. Any other does something: it's kept in its place among
// what a line does, made once, and lost where nothing is written of it. One that gives by what it's given (GetActorBounds, FindChar), one
// that takes something out (FindAndRemoveChecked), and what asks the match's random are none of these.
// compiler/unreal/effects_coverage/run.mjs holds the list to what the members give, and compiler/unreal/lost_lines to the rest

static const struct {
    const char *of, *names; // Each with a space after it
} harmless_calls[] = {
    {"",
        "Cast ECC_TO_BITFIELD FAttachmentTransformRules FCollisionObjectQueryParams FDetachmentTransformRules FLatentActionInfo GetNameSafe GetNum GetTypeHash "
        "HashCombine IsValid LexToString PurrAsset TActorRange UE_ARRAY_COUNT "},
    {"AActor",
        "ActorHasTag FindComponentByClass FindComponentByInterface Get GetActorEnableCollision GetActorForwardVector GetActorLocation GetActorQuat "
        "GetActorRightVector GetActorRotation GetActorScale3D GetActorTransform GetActorUpVector GetAttachParentActor GetDistanceTo GetDotProductTo "
        "GetHorizontalDistanceTo GetHorizontalDotProductTo GetLifeSpan GetName GetOwner GetSquaredDistanceTo GetSquaredHorizontalDistanceTo GetTransform "
        "GetVelocity GetVerticalDistanceTo GetWorld GetWorldTimerManager HasAuthority IsA IsActorBeingDestroyed IsAttachedTo IsHidden IsOwner "},
    {"Algo",
        "FindBy MaxElement MaxElementBy MinElement MinElementBy "},
    {"Chunks",
        "ChunkAt Linger Size "},
    {"FAudience",
        "All Contains From None Only "},
    {"FBox",
        "GetCenter GetExtent GetSize IsInside "},
    {"FCString",
        "Atof Atoi Strcmp Strlen "},
    {"FChar",
        "IsAlnum IsAlpha IsDigit IsHexDigit IsLower IsPunct IsUpper IsWhitespace ToLower ToUpper "},
    {"FColor",
        "ReinterpretAsLinear ToHex ToString WithAlpha "},
    {"FDataTableRowHandle",
        "GetRow IsNull "},
    {"FHitResult",
        "GetActor "},
    {"FIntPoint",
        "ComponentMax ComponentMin GetMax GetMin Size SizeSquared ToString "},
    {"FIntVector",
        "GetMax GetMin "},
    {"FLinearColor",
        "CopyWithNewOpacity Desaturate Dist Equals GetClamped GetLuminance GetMax GetMin HSVToLinearRGB IsAlmostBlack LerpUsingHSV LinearRGBToHSV MakeFromHSV8 "
        "MakeRandomSeededColor ToFColor ToFColorSRGB ToString "},
    {"FMatchNavigation",
        "For MaskOf "},
    {"FMatchTask",
        "IsRunning "},
    {"FMath",
        "Abs Acos Asin Atan Atan2 BiLerp CInterpTo CeilToFloat CeilToInt Clamp ClampAngle ClosestPointOnInfiniteLine ClosestPointOnLine ClosestPointOnSegment "
        "Cos CountBits CubicInterp DegreesToRadians DivideAndRoundDown DivideAndRoundNearest DivideAndRoundUp DynamicWeightedMovingAverage Exp "
        "FInterpConstantTo FInterpTo FindDeltaAngleDegrees FindDeltaAngleRadians FixedTurn FloorLog2 FloorToFloat FloorToInt Fmod Frac Fractional "
        "GetMappedRangeValueClamped GetMappedRangeValueUnclamped GetRangePct GetRangeValue GetReflectionVector GreatestCommonDivisor GridSnap InterpCircularIn "
        "InterpCircularInOut InterpCircularOut InterpEaseIn InterpEaseInOut InterpEaseOut InterpExpoIn InterpExpoInOut InterpExpoOut InterpSinIn InterpSinInOut "
        "InterpSinOut InterpStep InvSqrt IsNearlyEqual IsNearlyZero IsPowerOfTwo IsWithin IsWithinInclusive LeastCommonMultiplier Lerp LinePlaneIntersection "
        "Log2 LogX Loge MakePulsatingValue Max Max3 Min Min3 PerlinNoise1D PointDistToLine PointDistToSegment PointDistToSegmentSquared Pow QInterpTo "
        "RInterpConstantTo RInterpTo RadiansToDegrees RoundToFloat RoundToInt RoundToInt32 RoundUpToPowerOfTwo Sign Sin SmoothStep Sqrt Square Tan TruncToFloat "
        "TruncToInt UnwindDegrees UnwindRadians VInterpConstantTo VInterpTo Vector2DInterpConstantTo Vector2DInterpTo WeightedMovingAverage Wrap "},
    {"FMatrix",
        "GetOrigin GetScaleVector GetScaledAxis GetUnitAxis Rotator ToQuat "},
    {"FName",
        "Compare GetNumber IsEqual IsNone IsValid LexicalLess ToString "},
    {"FPlayerCamera",
        "Of "},
    {"FQuat",
        "AngularDistance Dot Equals Euler FastLerp FindBetween FindBetweenNormals FindBetweenVectors GetAngle GetAxisX GetAxisY GetAxisZ GetForwardVector "
        "GetInverse GetNormalized GetRightVector GetRotationAxis GetShortestArcWith GetTwistAngle GetUpVector Inverse IsIdentity IsNormalized MakeFromEuler "
        "MakeFromRotationVector MakeFromRotator RotateVector Rotator Size SizeSquared Slerp ToRotationVector ToString UnrotateVector Vector "},
    {"FRichCurve",
        "Eval IsEmpty "},
    {"FRotationMatrix",
        "GetScaledAxis GetUnitAxis MakeFromX MakeFromXY MakeFromXZ MakeFromY MakeFromZ Rotator ToQuat "},
    {"FRotator",
        "Clamp ClampAxis Equals Euler GetDenormalized GetInverse GetNormalized GridSnap IsNearlyZero IsZero MakeFromEuler NormalizeAxis Quaternion "
        "RotateVector ToString UnrotateVector Vector "},
    {"FRuntimeCurveLinearColor",
        "GetClampedLinearColorValue GetLinearColorValue GetUnadjustedLinearColorValue "},
    {"FRuntimeFloatCurve",
        "GetRichCurve GetRichCurveConst "},
    {"FRuntimeVectorCurve",
        "GetValue "},
    {"FString",
        "ChrN Compare Contains ConvertTabsToSpaces EndsWith Equals Find FormatAsNumber FromInt IsEmpty IsNumeric IsValidIndex Left "
        "LeftChop LeftPad Len MatchesWildcard Mid Printf Replace Reverse Right RightChop RightPad SanitizeFloat StartsWith ToBool ToLower ToUpper TrimEnd "
        "TrimStart TrimStartAndEnd "},
    {"FText",
        "AsNumber FromString ToString "},
    {"FTimerDelegate",
        "CreateLambda CreateUObject CreateWeakLambda "},
    {"FTimerHandle",
        "IsValid "},
    {"FTimerManager",
        "GetTimerElapsed GetTimerRate GetTimerRemaining IsTimerActive IsTimerPaused TimerExists "},
    {"FTransform",
        "Equals GetDeterminant GetLocation GetMaximumAxisScale GetMinimumAxisScale GetRelativeTransform GetRelativeTransformReverse GetRotation GetScale3D "
        "GetScaled GetScaledAxis GetTranslation GetUnitAxis Inverse InverseTransformPosition InverseTransformPositionNoScale InverseTransformRotation "
        "InverseTransformVector InverseTransformVectorNoScale Rotator ToString TransformPosition TransformPositionNoScale TransformRotation TransformVector "
        "TransformVectorNoScale "},
    {"FVector",
        "AllComponentsEqual BoundToBox BoundToCube Coincident ComponentMax ComponentMin ContainsNaN CosineAngle2D Cross CrossProduct DegreesToRadians Dist "
        "Dist2D DistSquared DistSquared2D DistSquaredXY DistXY Distance Dot DotProduct Equals GetAbs GetAbsMax GetAbsMin GetClampedToMaxSize "
        "GetClampedToMaxSize2D GetClampedToSize GetClampedToSize2D GetMax GetMin GetSafeNormal GetSafeNormal2D GetSignVector GetUnsafeNormal GridSnap "
        "HeadingAngle IsNearlyZero IsNormalized IsUniform IsUnit IsZero Length Max Min MirrorByVector Orthogonal Parallel PointPlaneDist PointPlaneProject "
        "PointsAreNear PointsAreSame ProjectOnTo ProjectOnToNormal RadiansToDegrees Reciprocal RotateAngleAxis Rotation Size Size2D SizeSquared SizeSquared2D "
        "SquaredLength ToCompactString ToOrientationQuat ToOrientationRotator ToString Triple UnitCartesianToSpherical VectorPlaneProject "},
    {"FVector2D",
        "Clamp ClampAxes CrossProduct DistSquared Distance Dot DotProduct Equals GetAbs GetAbsMax GetMax GetMin GetRotated GetSafeNormal GetSignVector IntPoint "
        "IsNearlyZero IsZero Length Max Min RoundToVector Size SizeSquared ToString "},
    {"FVector4",
        "GetSafeNormal GetUnsafeNormal3 IsNearlyZero3 IsUnit3 "},
    {"Input",
        "Axis Axis2D Axis3D Completed GetControlRotation IsKeyDown Started Triggered WasKeyJustPressed WasKeyJustReleased "},
    {"Match",
        "CapsuleHalfHeight DeltaTime Dt FindAll FixedDeltaTime FixedTime FloorMotion GravityZ Result T Tick Time TimeScale TimeSinceLevelLoad UnscaledDeltaTime "
        "UnscaledTime "},
    {"TArray",
        "Contains Find FindByKey FindByPredicate FindLast FindLastByPredicate IndexOfByKey IsEmpty IsValidIndex Last Num Top "},
    {"TMap",
        "Contains Find FindKey FindRef IsEmpty Num "},
    {"TPair",
        "Key Value "},
    {"TSet",
        "Contains Find IsEmpty Num "},
    {"UActorComponent",
        "Get GetOwner "},
    {"UCurveFloat",
        "GetFloatValue "},
    {"UCurveLinearColor",
        "GetClampedLinearColorValue GetLinearColorValue GetUnadjustedLinearColorValue "},
    {"UCurveVector",
        "GetVectorValue "},
    {"UDataTable",
        "FindRow "},
    {"UEnum",
        "GetValueAsString "},
    {"UGameplayStatics",
        "GetActorOfClass GetCurrentLevelName GetStreamingLevel "},
    {"UInterface",
        "Get GetInterface GetObject "},
    {"UKismetMathLibrary",
        "AverageOfIntArray BMax CInterpTo Clamp ClampVectorSize ComposeRotators ComposeTransforms Conv_LinearColorToColor Conv_LinearColorToVector "
        "Convert1DTo2D Convert1DTo3D Convert2DTo1D Convert3DTo1D CreateVectorFromYawPitch DegAcos DegAsin DegAtan DegAtan2 DegCos DegSin DegTan "
        "Divide_DoubleDouble Divide_VectorFloat Divide_VectorInt Divide_VectorVector DotProduct2D DynamicWeightedMovingAverage_FRotator "
        "DynamicWeightedMovingAverage_FVector DynamicWeightedMovingAverage_Float Ease FCeil64 FClamp FFloor64 FInterpEaseInOut FInterpTo FInterpTo_Constant "
        "FindClosestPointOnLine FindClosestPointOnSegment FindLookAtRotation FindRelativeLookAtRotation GenericPercent_FloatFloat GetDirectionUnitVector "
        "GetForwardVector GetPointDistanceToLine GetPointDistanceToSegment GetReflectionVector GetRightVector GetUpVector GetVectorArrayAverage "
        "GreaterGreater_VectorRotator HSVToRGB Hypotenuse InRange_FloatFloat InRange_IntInt InverseTransformDirection InverseTransformLocation "
        "InverseTransformRotation InvertTransform IsPointInBox IsPointInBoxWithTransform Lerp LessLess_VectorRotator LinearColorLerp LinearColorLerpUsingHSV "
        "Log MakeColor MakeRelativeTransform MakeRotFromX MakeRotFromXY MakeRotFromXZ MakeRotFromY MakeRotFromYX MakeRotFromYZ MakeRotFromZ MakeRotFromZX "
        "MakeRotFromZY MakeRotationFromAxes MakeRotator MakeTransform MapRangeClamped MapRangeUnclamped MedianOfIntArray MirrorVectorByNormal MultiplyByPi "
        "NearlyEqual_TransformTransform NegateRotator NormalizeToRange NormalizedDeltaRotator Percent_IntInt PointsAreCoplanar ProjectPointOnToPlane "
        "ProjectVectorOnToPlane ProjectVectorOnToVector Quat_MakeFromRotationVector Quat_ToRotationVector REase RInterpTo RInterpTo_Constant RLerp "
        "RotateAngleAxis RotatorFromAxisAndAngle Round64 SafeDivide SelectColor SelectFloat SelectInt SelectVector Sqrt TEase TInterpTo TLerp ToHex_LinearColor "
        "TransformDirection TransformLocation TransformRotation VEase VInterpTo VInterpTo_Constant VLerp Vector_Distance WeightedMovingAverage_FRotator "
        "WeightedMovingAverage_FVector WeightedMovingAverage_Float Wrap "},
    {"UKismetStringLibrary",
        "Concat_StrStr Contains Conv_IntToString FindSubstring GetSubstring LeftChop Len Mid Replace StartsWith TimeSecondsToString ToUpper "},
    {"UNavModifierComponent",
        "CanEverAffectNavigation Get GetOwner "},
    {"UObject",
        "GetClass GetName IsA StaticClass "},
    {"UPhysicsConstraintComponent",
        "Get GetComponentLocation GetCurrentSwing1 GetCurrentSwing2 GetCurrentTwist GetOwner IsBroken "},
    {"UPrimitiveComponent",
        "CanEverAffectNavigation ComponentHasTag Get GetAngularDamping GetCenterOfMass GetCollisionEnabled GetComponentLocation GetComponentQuat "
        "GetComponentRotation GetComponentScale GetComponentToWorld GetComponentTransform GetComponentVelocity GetDesiredAreaClass GetForwardVector "
        "GetLinearDamping GetMass GetMaxAngularVelocityInRadians GetOwner GetPhysicsAngularVelocityInDegrees GetPhysicsAngularVelocityInRadians "
        "GetPhysicsLinearVelocity GetPhysicsLinearVelocityAtPoint GetRelativeLocation GetRelativeRotation GetRelativeTransform GetRightVector "
        "GetScaledBoxExtent GetScaledCapsuleHalfHeight GetScaledCapsuleHalfHeight_WithoutHemisphere GetScaledCapsuleRadius GetScaledSphereRadius GetSocketLocation "
        "GetSocketTransform GetUnscaledBoxExtent GetUnscaledCapsuleHalfHeight GetUnscaledCapsuleRadius GetUnscaledSphereRadius GetUpVector IsAnyRigidBodyAwake "
        "IsCollisionEnabled IsGravityEnabled IsPhysicsCollisionEnabled IsQueryCollisionEnabled IsSimulatingPhysics IsVisible "},
    {"UPurrAnimatorComponent",
        "Get GetAnimatorTransitionInfo GetApplyRootMotion GetBoneLocation GetBool GetCurrentAnimatorStateInfo GetCurrentStateName GetDeltaPosition GetFloat "
        "GetInteger GetLayerIndex GetLayerWeight GetNextAnimatorStateInfo GetPlayRate GetSocketLocation GetSocketTransform HasState IsInTransition "},
    {"UPurrBodyComponent",
        "Get GetAngularDamping GetCenterOfMass GetLinearDamping GetMass GetMaxAngularVelocityInRadians GetPhysicsAngularVelocityInDegrees "
        "GetPhysicsAngularVelocityInRadians GetPhysicsLinearVelocity GetPhysicsLinearVelocityAtPoint IsAnyRigidBodyAwake IsGravityEnabled IsRewindEnabled "
        "IsSimulatingPhysics "},
    {"UPurrWheelComponent",
        "Get GetBrakeTorque GetComponentLocation GetComponentRotation GetDriveTorque GetForwardFriction GetForwardSlip GetGroundActor GetGroundForce "
        "GetGroundForwardVector GetGroundNormal GetGroundPoint GetGroundRightVector GetOwner GetRPM GetRestLocation GetSidewaysFriction GetSidewaysSlip "
        "GetSpringRate GetSprungMass GetSteerAngle GetSuspensionDamping GetSuspensionForceHeight GetSuspensionMaxDrop GetSuspensionMaxRaise GetSuspensionOffset "
        "GetWheelAngularVelocity GetWheelDampingRate GetWheelMass GetWheelRadius IsGrounded IsSuspensionExpansionLimited IsWheelEnabled "},
    {"USceneComponent",
        "Get GetComponentLocation GetComponentRotation GetComponentScale GetComponentTransform GetForwardVector GetOwner GetRelativeLocation "
        "GetRelativeRotation GetRelativeTransform GetRightVector GetUpVector "},
    {"UWorld",
        "GetTimerManager "},
};

// The class of Unreal's that a call of what's of `t` is of
static const char *class_called(const type *t)
{
    if (t->kind == K_LIST) return "TArray";
    if (t->kind == K_MAP) return "TMap";
    if (t->kind == K_SET) return "TSet";
    if (t->kind == K_CLASS) return "UObject";
    if ((t->kind == K_STRUCT || t->kind == K_ASSET) && t->of) return str_to_cstr(t->of->name);
    if (t->kind != K_OBJECT || !t->of) return str_to_cstr(t->name);
    if (is_wheel(t)) return "UPurrWheelComponent";
    if (is_collider(t)) return "UPrimitiveComponent";
    if (is_scene(t)) return "USceneComponent";
    if (is_modifier(t)) return "UNavModifierComponent";
    if (is_apart(t)) return "UPhysicsConstraintComponent";
    return t->of->component ? "UActorComponent" : t->of->face ? "UInterface" : "AActor";
}

// Whether `name` of the class `of` is listed, or of any with no `of`
static bool listed(const char *of, const char *name)
{
    const size_t size = strlen(name);
    for (size_t i = 0; i < sizeof harmless_calls / sizeof *harmless_calls; i++) {
        if (of && strcmp(harmless_calls[i].of, of) != 0) continue;
        for (const char *at = harmless_calls[i].names; *at; at = strchr(at, ' ') + 1)
            if (strncmp(at, name, size) == 0 && at[size] == ' ') return true;
    }
    return false;
}

// Whether a listed call writes in what it's given all the same: `Items.Find(Item, Index)`. An FString's second is an ESearchCase
static bool fills(const expr *e)
{
    const str n = e->a->name;
    return e->args.count == 2 && (str_eq_c(n, "Find") || str_eq_c(n, "FindLast")) && e->args.items[1]->kind != E_SCOPE && !(e->asked_of && e->asked_of->kind == K_STRING);
}

// Whether `e`, a call, is one of them, or of a method of a .purr file's whose header says it changes nothing: it's const, and
// none it's given is a T&
static bool harmless(const lowering *l, const expr *e)
{
    const expr *const f = e->a;
    if (e->kind != E_CALL || (f->kind != E_NAME && f->kind != E_SCOPE && f->kind != E_MEMBER)) return false;
    const method *const own = f->kind == E_MEMBER && e->asked_of && e->asked_of->kind == K_STRUCT && e->asked_of->of ? cpp_method(e->asked_of->of, f->name) : NULL;
    if (own && own->purr) {
        bool changes = !own->constant;
        for (int i = 0; i < own->params.count; i++) changes |= own->params.items[i].changes;
        return !changes;
    }
    if (of_the_game(l, f->name) || fills(e)) return false;
    const char *const name = str_to_cstr(f->name);
    if (f->kind == E_NAME) return listed("", name) || listed("AActor", name);
    if (f->kind == E_SCOPE) return listed(strcmp(name, "StaticClass") == 0 ? "UObject" : str_to_cstr(f->scope), name); // Each class has its own
    if (f->a->kind == E_CALL && str_eq_c(f->a->a->name, "GetWorld")) return listed("UWorld", name);
    if (!e->asked_of) return !l->said && listed(NULL, name); // Not read yet: the pass that writes it knows
    return listed(class_called(e->asked_of), name) || (e->asked_of->kind == K_ASSET && listed("UObject", name));
}
