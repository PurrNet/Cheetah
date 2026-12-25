// Included by lower.c: a Blueprint's Timeline node in the match: what one keeps, and what its
// component is asked. What it runs as it goes, its Update, its Finished and its event tracks, is the graph's own, so the
// editor writes that (PurrGraphTimelines.cpp). Each does what Unreal's FTimeline does.

static char timeline_types[] =
    "UENUM() enum class ETimelineDirection : uint8 { Forward, Backward };\n"
    // bBegan: it was put somewhere, before which its tracks give 0. bBack: which way it went then, which its Direction says
    "USTRUCT() struct FPurrTimeline { GENERATED_BODY() UPROPERTY() float Position = 0; UPROPERTY() float PlayRate = 1; UPROPERTY() float Length = 5;\n"
    "UPROPERTY() bool bPlaying = false; UPROPERTY() bool bReverse = false; UPROPERTY() bool bLooping = false; UPROPERTY() bool bIgnoreTimeDilation = false;\n"
    "UPROPERTY() bool bBegan = false; UPROPERTY() bool bBack = false;\n"
    "void Play() { bReverse = false; bPlaying = true; }\n"
    "void Reverse() { bReverse = true; bPlaying = true; }\n"
    "bool IsReversing() const { return bPlaying && bReverse; }\n"
    "ETimelineDirection::Type GetDirection() const { return bBack ? ETimelineDirection::Backward : ETimelineDirection::Forward; }\n"
    "float GetScaledTimelineLength() const { return PlayRate != 0 ? Length / PlayRate : 0.0f; }\n"
    // Where it goes to in so many seconds, and then with what it goes round, which a time no length can be taken from ends
    "float After(float Seconds) const { return Position + Seconds * (bReverse ? -PlayRate : PlayRate); }\n"
    "float Round(float To) const\n"
    "{\n"
    "    if (Length <= 0) return 0;\n"
    "    while (To > Length && To - Length < To) To -= Length;\n"
    "    while (To < 0 && To + Length > To) To += Length;\n"
    "    return FMath::Clamp(To, 0.0f, Length);\n"
    "}\n"
    // It's at To now, and what was passed on the way there is from First on, and before Last
    "void Go(float To, float& First, float& Last)\n"
    "{\n"
    "    First = bReverse ? To : Position;\n"
    "    Last = bReverse ? Position : To;\n"
    "    if (!bReverse && Last == Length) Last += 0.0001f;\n"
    "    if (bReverse && First == 0) First -= 0.0001f;\n"
    "    Position = To;\n"
    "    bBegan = true;\n"
    "    bBack = bReverse;\n"
    "}\n"
    "bool Passes(float First, float Last, float Time) const { return bReverse ? Time > First && Time <= Last : Time >= First && Time < Last; }\n"
    "};\n";
