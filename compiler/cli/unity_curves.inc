// Unity's AnimationCurve and Gradient as the simulation's: the lowering gives
// each a struct whose fields name the keys Unity saves it under (compiler/csharp/Lowering/Lowerer.Unity.Curves.cs,
// CurveShape), which put_form writes as it writes any struct of the game's. What the simulation doesn't work out is
// refused here, as the asset is written: a gradient of Unity's perceptual blend.
//
// Included by unity_assets.c, whose types and helpers it uses.

// Whether the value of shape `s` at `path` is one the simulation works out: false, said, for a Gradient whose Mode is
// Perceptual Blend (Unity's m_Mode 2)
static bool curve_taken(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path)
{
    if (!s->type || strcmp(s->type, "UnityGradient") != 0) return true;
    char inner[512];
    snprintf(inner, sizeof inner, "%s.m_Mode", path);
    const char *mode = get_flat(o, inner);
    if (!mode || strtol(mode, NULL, 10) != 2) return true;
    char *object = object_said(e, n);
    text field = {0};
    field_said(e, o, path, &field);
    say_error_at(e->file->local, 0, 0,
                 "%s's %s is a Gradient whose Mode is Perceptual Blend, which mixes its colors in a space of their "
            "own (Oklab) that the simulation's math doesn't carry: it works out Blend and Fixed. Set the gradient's Mode to "
            "Blend in the Inspector, with a key between two whose blend should look even", object, field.s);
    e->p->failed = true;
    free(field.s);
    free(object);
    return false;
}
