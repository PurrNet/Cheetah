// The match's animator: an Actor's UPurrAnimatorComponent is packages/animator's Animated on
// its own entity, playing the Animation Blueprint the editor read (PurrAnimators.cpp). Its methods are `animator_types`',
// each with the Purr a call of it is; the systems below are what an animator does besides, and are written where a game
// has one.
// Included by lower.c, above static_call.
//
// A parameter, a state, a layer and a bone go by a name, which is an FName in C++: written there it's worked out here, to
// the hash the editor gives the same name, and one worked out as the match plays is hashed then. Each one written is told
// the editor too, which says so where the Animation Blueprint of an Actor of that class has none of the name.
//
// In a form, beside geometry.inc's $s and $0: $m is the Actor's matrix in the world and $t the tick's Time. One after a |
// is for a call that gives more than it has to.

static const char animator_types[] =
    "USTRUCT(meta = (Purr = \"Animator.StateInfo\")) struct FAnimatorStateInfo { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"normalizedTime\")) float NormalizedTime = 0; UPROPERTY(meta = (Purr = \"length\")) float Length = 0;\n"
    "UPROPERTY(meta = (Purr = \"speed\")) float Speed = 0; UPROPERTY(meta = (Purr = \"speedMultiplier\")) float SpeedMultiplier = 1;\n"
    "UPROPERTY(meta = (Purr = \"loop\")) bool bLoop = false;\n"
    "UFUNCTION(meta = (Purr = \"UnrealIsState($s, $0)\")) bool IsName(FName State) const; };\n"
    "USTRUCT(meta = (Purr = \"Animator.TransitionInfo\")) struct FAnimatorTransitionInfo { GENERATED_BODY()\n"
    "UPROPERTY(meta = (Purr = \"normalizedTime\")) float NormalizedTime = 0; UPROPERTY(meta = (Purr = \"duration\")) float Duration = 0; };\n"
    "USTRUCT(meta = (Purr = \"Animator.Animated\")) struct UPurrAnimatorComponent { GENERATED_BODY()\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetValue($s, $0, $1)|Animator.SetValue($s, $0, $1, $2, $3)\")) void SetFloat(FName Parameter, float Value, float DampTime = 0, float DeltaTime = 0);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetValue($s, $0, float($1))\")) void SetInteger(FName Parameter, int32 Value);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetValue($s, $0, ($1) ? 1.0 : 0.0)\")) void SetBool(FName Parameter, bool bValue);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetTrigger($s, $0)\")) void SetTrigger(FName Parameter);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetValue($s, $0, 0)\")) void ResetTrigger(FName Parameter);\n"
    "UFUNCTION(meta = (Purr = \"Animator.Value($s, $0)\")) float GetFloat(FName Parameter) const;\n"
    "UFUNCTION(meta = (Purr = \"int(Animator.Value($s, $0))\")) int32 GetInteger(FName Parameter) const;\n"
    "UFUNCTION(meta = (Purr = \"(Animator.Value($s, $0) != 0)\")) bool GetBool(FName Parameter) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealPlay($s, $0, $1, $2, false)\")) void Play(FName State, int32 Layer = -1, float NormalizedTime = -1);\n"
    "UFUNCTION(meta = (Purr = \"UnrealPlay($s, $0, $1, $2, true)\")) void PlayInFixedTime(FName State, int32 Layer = -1, float FixedTime = -1);\n"
    "UFUNCTION(meta = (Purr = \"UnrealCrossFade($s, $0, $1, $2, $3, false)\")) void CrossFade(FName State, float NormalizedTransitionDuration, int32 Layer = -1, float NormalizedTimeOffset = 0);\n"
    "UFUNCTION(meta = (Purr = \"UnrealCrossFade($s, $0, $1, $2, $3, true)\")) void CrossFadeInFixedTime(FName State, float FixedTransitionDuration, int32 Layer = -1, float FixedTimeOffset = 0);\n"
    "UFUNCTION(meta = (Purr = \"Animator.Rebind($s)\")) void Rebind();\n"
    "UFUNCTION(meta = (Purr = \"Animator.CurveValue($s, $0)\")) float GetCurveValue(FName Curve) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealStateNow($s, $0)\")) FString GetCurrentStateName(int32 Layer = 0) const;\n"
    "UFUNCTION(meta = (Purr = \"Animator.Info($s, $0, false)\")) FAnimatorStateInfo GetCurrentAnimatorStateInfo(int32 Layer = 0) const;\n"
    "UFUNCTION(meta = (Purr = \"Animator.Info($s, $0, true)\")) FAnimatorStateInfo GetNextAnimatorStateInfo(int32 Layer = 0) const;\n"
    "UFUNCTION(meta = (Purr = \"Animator.InTransition($s, $0)\")) bool IsInTransition(int32 Layer = 0) const;\n"
    "UFUNCTION(meta = (Purr = \"Animator.Transitioning($s, $0)\")) FAnimatorTransitionInfo GetAnimatorTransitionInfo(int32 Layer = 0) const;\n";
// ...and the rest of it: C's own limit is on what one text has
static const char animator_poses[] =
    "UFUNCTION(meta = (Purr = \"(Animator.StateOfHash($s.controller, $1, $0) >= 0)\")) bool HasState(int32 Layer, FName State) const;\n"
    "UFUNCTION(meta = (Purr = \"$0\")) int32 GetLayerIndex(FName Layer) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealLayerWeight($s, $0)\")) float GetLayerWeight(int32 Layer) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSetLayerWeight($s, $0, $1)\")) void SetLayerWeight(int32 Layer, float Weight);\n"
    "UFUNCTION(meta = (Purr = \"$s.speed\")) float GetPlayRate() const;\n"
    "UFUNCTION(meta = (Purr = \"$s.speed = $0\")) void SetPlayRate(float Rate);\n"
    "UFUNCTION(meta = (Purr = \"$s.applyRootMotion\")) bool GetApplyRootMotion() const;\n"
    "UFUNCTION(meta = (Purr = \"$s.applyRootMotion = $0\")) void SetApplyRootMotion(bool bApply);\n"
    "UFUNCTION(meta = (Purr = \"Math.Mul($m, float4($s.rootPosition, 0)).xyz\")) FVector GetDeltaPosition() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealRootTurn($r, $s)\")) FRotator GetDeltaRotation() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealRootTurn($r, $s)\")) FQuat GetDeltaQuat() const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSocketPlace($m, $s, $0)\")) FVector GetSocketLocation(FName Socket) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSocketTurn($r, $f, $s, $0)\")) FRotator GetSocketRotation(FName Socket) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSocketTurn($r, $f, $s, $0)\")) FQuat GetSocketQuaternion(FName Socket) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSocketAt($m, $r, $f, $s, $0)\")) FTransform GetSocketTransform(FName Socket) const;\n"
    "UFUNCTION(meta = (Purr = \"UnrealSocketPlace($m, $s, $0)\")) FVector GetBoneLocation(FName Bone) const;\n"
    "UFUNCTION(meta = (Purr = \"($0 >= 0)\")) bool DoesSocketExist(FName Socket) const;\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKPosition($s, $t, $0, Math.Transform(Math.Inverse($m), $1))\")) void SetIKPosition(FName Bone, FVector Location);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKPositionWeight($s, $t, $0, $1)\")) void SetIKPositionWeight(FName Bone, float Weight);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKRotation($s, $t, $0, UnrealTurnedUnder($r, $f, $1))\")) void SetIKRotation(FName Bone, FQuat Rotation);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKRotationWeight($s, $t, $0, $1)\")) void SetIKRotationWeight(FName Bone, float Weight);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKHintPosition($s, $t, $0, Math.Transform(Math.Inverse($m), $1))\")) void SetIKHintPosition(FName Bone, FVector Location);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetIKHintPositionWeight($s, $t, $0, $1)\")) void SetIKHintPositionWeight(FName Bone, float Weight);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetLookAtPosition($s, $t, Math.Transform(Math.Inverse($m), $0))\")) void SetLookAtPosition(FVector Location);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetLookAtWeight($s, $t, $0, $1, $2, $3, $4)\")) void SetLookAtWeight(float Weight, float BodyWeight = 0, float HeadWeight = 1, float EyesWeight = 0, float ClampWeight = 0.5f);\n"
    "UFUNCTION(meta = (Purr = \"Animator.SetLookAtHead($s, $t, $0)\")) void SetLookAtBone(FName Bone); };\n";

#define ANIMATED "Animator.Animated"

static const char *animated(lowering *l, const bool writes)
{
    reach(l, N_ANIMATOR | (writes ? N_ANIMATOR_SET : 0));
    return "purrAnimator";
}

// ---------------------------------------------------------------------------
// Names

// Unity's Animator.StringToHash, which the package has its names by, of `name` in small letters: an FName is the same
// in either
static int name_hash(const str name)
{
    unsigned crc = ~0u;
    for (int i = 0; i < name.len; i++) {
        const unsigned char c = (unsigned char)name.ptr[i];
        crc ^= c >= 'A' && c <= 'Z' ? c + 32u : c;
        for (int k = 0; k < 8; k++) crc = crc & 1 ? crc >> 1 ^ 0xEDB88320u : crc >> 1;
    }
    return (int)~crc;
}

// A constant's type that is a name's or a text's, which code reads as what it's written as: static inline const FName
// Speed = TEXT("Speed"), static constexpr const TCHAR* Speed = TEXT("Speed")
static bool is_word(const type *t)
{
    return is_fname(t) || (t && t->kind == K_BAD && (str_eq_c(t->name, "TCHAR") || str_eq_c(t->name, "FStringView") || str_eq_c(t->name, "FLazyName")));
}

// The constant of names that `e` names, NULL where it's none
static const field *word_of(const lowering *l, const expr *e)
{
    if ((e->kind != E_NAME && e->kind != E_SCOPE) || (e->kind == E_NAME && find_local(l, e->name))) return NULL;
    const decl *of = e->kind == E_SCOPE ? cpp_find(&l->prog, e->scope) : l->m ? l->m->owner : l->in;
    const field *f = of && of->kind == D_CLASS ? field_of(of, e->name, NULL) : NULL;
    const decl *alone = !of || (!f && e->kind == E_NAME) ? lone_constant(l, e) : NULL;
    if (alone) f = &alone->fields.items[0];
    return f && f->constant && is_word(f->type) ? f : NULL;
}

static value word_value(lowering *l, const expr *e, const field *f)
{
    if (f->value) {
        const expr *is = cpp_parse_default(&l->prog, f);
        const value v = lower_expr(l, is);
        return is_fname(f->type) && v.type->kind == K_STRING ? (value){.s = as(l, v, &t_name, is->at), .type = &t_name, .simple = v.simple, .compound = v.compound, .is_constant = v.is_constant} : v;
    }
    SAY(l, e->at, "PUE0018: " STR_FMT " has no text where it's declared, so purr can't read it", STR_ARG(f->name));
    NOTE(l, "write it there: static inline const FName " STR_FMT " = TEXT(\"...\");", STR_ARG(f->name));
    return lost(l);
}

// What the editor looks for in the Animation Blueprints of `of`'s Actors: "parameter", "state", "layer", "bone" or "curve"; and
// "head", a bone to look with where the class says none with SetLookAtBone, which is "looks".
// `of` is NULL where the code says no class, or asks whether there's one
typedef struct wanted {
    const char *what, *type;
    const decl *of;
} wanted;

// Code sets a variable whose name or animator the match alone knows, so the editor can't say that none sets one. Or it asks
// for a curve whose name it alone knows, so the match has them all
static void tell_any(lowering *l, const wanted *w, const loc at)
{
    const bool curve = w && strcmp(w->what, "curve") == 0;
    if (l->said && w && (curve || strcmp(w->what, "parameter") == 0)) sb_printf(&l->asks, "animator\t*\tany%s\t\t\t%s:%d\n", curve ? " curve" : "", diag_source(at.file)->path, at.line);
}

// `w`: NULL for a state of any animator's: an FAnimatorStateInfo::IsName's where the code doesn't say who was asked
static void tell_wanted(lowering *l, const wanted *w, const str name, const loc at)
{
    const bool all = !w || (!w->of && strcmp(w->what, "curve") == 0);
    if (!all && !w->of) tell_any(l, w, at);
    if (!l->said || (!all && !w->of)) return;
    sb_printf(&l->asks, "animator\t%s\t%s\t" STR_FMT "\t%s\t%s:%d\n", all ? "*" : str_to_cstr(w->of->name), w ? w->what : "state", STR_ARG(name), w && w->type ? w->type : "", diag_source(at.file)->path,
        at.line);
}

static bool makes_name(const expr *e)
{
    if (e->args.count != 1) return false;
    return e->kind == E_MAKE ? e->type && str_eq_c(e->type->name, "FName") : e->kind == E_CALL && e->a->kind == E_NAME && str_eq_c(e->a->name, "FName");
}

// The hash of the name `e` is
static char *name_value(lowering *l, const expr *e, const wanted *w)
{
    const char *const what = w ? w->what : "state";
    for (;;) { // FName(TEXT("Speed")), FName(*Combo)
        if (e->kind == E_PAREN || (e->kind == E_CAST && is_word(e->type))) e = e->a;
        else if (makes_name(e)) e = e->args.items[0];
        else if (e->kind == E_UNARY && str_eq_c(e->name, "*")) e = e->a;
        else break;
    }
    if (e->kind == E_STRING) {
        if (!e->name.len) {
            SAY(l, e->at, "PUE0018: this names no %s", what);
            return lost(l).s;
        }
        tell_wanted(l, w, e->name, e->at);
        return text("%d", name_hash(e->name));
    }
    if (e->kind == E_COND) {
        const char *const test = wrap((value){.s = lower_as(l, e->a, &t_bool).s, .compound = true}), *const one = name_value(l, e->b, w);
        return text("(%s ? %s : %s)", test, one, name_value(l, e->c, w));
    }
    const field *f = word_of(l, e);
    if (f && f->value) return name_value(l, cpp_parse_default(&l->prog, f), w);
    const value v = lower_expr(l, e);
    if (v.type->kind == K_BAD) return v.s;
    if (v.type->kind != K_STRING) {
        SAY(l, e->at, "PUE0018: this is " STR_FMT ", and the name of a %s goes here", STR_ARG(said_name(v.type)), what);
        NOTE(l, "write it as the Animation Blueprint has it, TEXT(\"Speed\"), an FName, or an FString worked out: FName(*FString::Printf(TEXT(\"Attack%%d\"), Combo))");
        return lost(l).s;
    }
    tell_any(l, w, e->at);
    own_need(l, "UnrealNameHash(");
    return text("UnrealNameHash(%s)", v.s);
}

// ---------------------------------------------------------------------------
// Calls

// `form`, a method's, with $s `on`, $0 and on `given`, $m `matrix` and $t the tick's Time
static char *animator_form(const str form, const char *on, const words *given, const char *matrix, const char *turn, const char *signs)
{
    sb out = {0};
    for (int i = 0; i < form.len; i++) {
        const char c = form.ptr[i], next = i + 1 < form.len ? form.ptr[i + 1] : '\0';
        if (c != '$') {
            sb_putn(&out, &c, 1);
            continue;
        }
        i++;
        sb_put(&out, next == 's' ? on : next == 'm' ? matrix : next == 'r' ? turn : next == 'f' ? signs : next == 't' ? "purrTime" : given->items[next - '0']);
    }
    return out.data;
}

static void say_no_animator(lowering *l, const expr *call, const str n, const decl *d)
{
    static const named instead[] = {
        {"GetAnimInstance", "the match reads the Animation Blueprint's states and variables, and never runs its AnimInstance. Animator->SetFloat(TEXT(\"Speed\"), Speed) sets a variable, and Animator->GetCurveValue(TEXT(\"Reach\")) reads a curve"},
        {"PlayAnimMontage", "the match plays the Animation Blueprint's states: Animator->Play(TEXT(\"Attack\")), or Animator->SetTrigger(TEXT(\"Attack\")), a bool that one transition takes"},
        {"Montage_Play", "the match plays the Animation Blueprint's states: Animator->Play(TEXT(\"Attack\")), or Animator->SetTrigger(TEXT(\"Attack\")), a bool that one transition takes"},
        {"PlayAnimation", "the match plays the Animation Blueprint's states: Animator->Play(TEXT(\"Attack\"))"},
        {"SetVector", "a transition's rule compares numbers and bools: SetFloat each part of the vector that one does"},
    };
    SAY(l, call->at, "PUE0007: a UPurrAnimatorComponent has no " STR_FMT, STR_ARG(n));
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) {
            NOTE(l, "%s", instead[i].purr);
            return;
        }
    suggestion near = suggest_start(n);
    for (int i = 0; i < d->methods.count; i++) suggest_consider(&near, d->methods.items[i]->name);
    if (l->said) suggest_note(&near);
}

// Animator->SetFloat(TEXT("Speed"), 3). `e`: another Actor, NULL for this one. `of`: its class, NULL where the code
// doesn't say
static value animator_call(lowering *l, const expr *call, const str n, const char *e, const decl *of)
{
    decl *const d = cpp_find(&l->prog, str_from("UPurrAnimatorComponent"));
    cpp_parse_decl(&l->prog, d);
    const method *m = cpp_method(d, n);
    if (!m) {
        say_no_animator(l, call, n, d);
        return lost(l);
    }
    int least = 0;
    while (least < m->params.count && !m->params.items[least].value) least++;
    if (!takes(l, call, least, m->params.count)) {
        sb all = {0};
        for (int i = 0; i < m->params.count; i++)
            sb_printf(&all, "%s" STR_FMT " " STR_FMT "%s", i ? ", " : "", STR_ARG(said_name(m->params.items[i].type)), STR_ARG(m->params.items[i].name), i >= least ? " (or none)" : "");
        NOTE(l, STR_FMT "(%s)", STR_ARG(m->name), all.data ? all.data : "");
        return lost(l);
    }
    const bool looks = str_eq_c(n, "SetLookAtBone");
    if (looks || str_eq_c(n, "SetLookAtWeight")) tell_wanted(l, &(wanted){.what = looks ? "looks" : "head", .of = e ? of : l->m->owner}, (str){0}, call->at);
    const bool sets = !m->constant, asks = str_eq_c(n, "HasState") || str_eq_c(n, "DoesSocketExist");
    if (!e && l->said) sb_printf(&l->asks, "animator\t" STR_FMT "\tuses\t\t\t%s:%d\n", STR_ARG(l->m->owner->name), diag_source(call->at.file)->path, call->at.line);
    const char *on = !e ? animated(l, sets) : sets ? "purrOther" : text("%s.Get<" ANIMATED ">(%s)", world(l, false), e);
    int layer = -1; // That a state is looked for in, where the code says it as a number
    for (int i = 0; i < m->params.count && i < call->args.count; i++) {
        double is;
        if (m->params.items[i].type->kind == K_INT && str_eq_c(m->params.items[i].name, "Layer") && constant_of(l, call->args.items[i], &is, 0)) layer = (int)is;
    }
    words given = {0};
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        const expr *one = i < call->args.count ? call->args.items[i] : cpp_parse_value(&l->prog, p->value);
        if (p->type->kind != K_NAME) {
            vec_push(given, lower_as(l, one, p->type).s);
            continue;
        }
        const bool parameter = str_eq_c(p->name, "Parameter"), state = str_eq_c(p->name, "State"), of_layer = str_eq_c(p->name, "Layer"), curve = str_eq_c(p->name, "Curve");
        const bool number_of = str_eq_c(n, "SetFloat") || str_eq_c(n, "GetFloat"), whole_of = str_eq_c(n, "SetInteger") || str_eq_c(n, "GetInteger");
        const wanted w = {.what = parameter ? "parameter" : state ? "state" : of_layer ? "layer" : curve ? "curve" : "bone",
            .type = state ? text("%d", layer) : !parameter ? NULL : number_of ? "Float" : whole_of ? "Int" : "Bool", .of = asks ? NULL : e ? of : l->m->owner};
        char *const hash = name_value(l, one, &w);
        if (of_layer) own_need(l, "UnrealLayerOf(");
        vec_push(given, state || curve ? hash : text("%s(%s.controller, %s)", parameter ? "Animator.ParameterOfHash" : of_layer ? "UnrealLayerOf" : "Animator.BoneOfHash", on, hash));
    }
    const char *const whole = m->purr, *const more = strchr(whole, '|');
    const str form = !more ? str_from(whole) : call->args.count > least ? str_from(more + 1) : (str){whole, (int)(more - whole)};
    const char *matrix = "";
    if (strstr(whole, "$m") && e) matrix = text("%s.LocalToWorld(%s)", world(l, false), e);
    else if (strstr(whole, "$m")) {
        const char *p = place(l, false);
        matrix = text("Math.Mul(%s.ParentToWorld(%s), float4x4.TRS(%s.localPosition, %s.localRotation, %s.localScale))", world(l, false), me(l), p, p, p);
    }
    // Its turn in the level, and the signs of its scale there, which its bones are seen through
    const char *const turn = strstr(whole, "$r") ? turn_of(l, e) : "";
    const char *const signs = !strstr(whole, "$f") ? "" : text("%s.ParentFlips(%s) * UnrealFlips(%s.localScale)", world(l, false), e ? e : me(l),
                                                               e ? text("%s.Get<Transform>(%s)", world(l, false), e) : place(l, false));
    if (strstr(whole, "$t")) reach(l, N_TIME);
    own_need(l, whole);
    char *s = animator_form(form, on, &given, matrix, turn, signs);
    if (!sets) {
        value got = m->returns->kind == K_TURN ? turn_made(l, s) : made(s, m->returns);
        if (m->returns->kind == K_STRUCT && str_eq_c(m->returns->of->name, "FAnimatorStateInfo") && (!e || of)) {
            wanted *const asked = NEW(wanted);
            *asked = (wanted){.what = "state", .type = text("%d", layer), .of = e ? of : l->m->owner};
            got.state = asked;
        }
        return got;
    }
    if (e) put_edit(l, call->at, ANIMATED, e, text("%s;", s));
    else put(l, call->at, "%s;", s);
    return made("", &t_void);
}

// ---------------------------------------------------------------------------
// What the match has of one besides

// The classes that hear an event, and where the first does
static loc hearing(const lowering *l, const decl *event, sb *classes)
{
    loc at = {0};
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        for (int k = 0; d->simulated && d->used && k < d->methods.count; k++) {
            const method *m = d->methods.items[k];
            if (m->mark != M_ON || m->watches || m->event.len + 1 != event->name.len || memcmp(m->event.ptr, event->name.ptr + 1, (size_t)m->event.len) != 0) continue;
            if (!classes->len) at = m->mark_at;
            sb_printf(classes, "%s" STR_FMT, classes->len ? " " : "", STR_ARG(d->name));
            break;
        }
    }
    return at;
}

// What a notify of an animation can be to the match: an event with at most a float, an int32 and an FString, which the
// notify of its name without the F gives. One that no code sends says who hears it, and where (PurrAnimBake.cpp)
static void tell_notifies(lowering *l)
{
    for (int i = 0; l->said && i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (!d->is_event || !d->used || d->declared || d->name.len < 2 || d->name.ptr[0] != 'F') continue;
        const char *fields[3] = {"", "", ""};
        bool can = true;
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (f->constant) continue;
            const int which = f->type->kind == K_FLOAT ? 0 : f->type->kind == K_INT ? 1 : f->type->kind == K_STRING ? 2 : -1;
            can &= which >= 0 && !fields[which][0];
            if (which >= 0) fields[which] = str_to_cstr(f->name);
        }
        sb classes = {0};
        const loc at = d->sent_to_match || d->sent_to_entity ? (loc){0} : hearing(l, d, &classes);
        sb_printf(&l->asks, "notify\t%.*s\t" STR_FMT "\t%s\t%s\t%s\t%s\t%s\t", d->name.len - 1, d->name.ptr + 1, STR_ARG(d->name), can ? "yes" : "no", fields[0], fields[1], fields[2],
            classes.len ? classes.data : "");
        if (classes.len) sb_printf(&l->asks, "%s:%d", diag_source(at.file)->path, at.line);
        sb_put(&l->asks, "\n");
    }
}

static void put_animators(lowering *l)
{
    static const char *const bodies[] = {
        "// The bone a shape is on (Animator.OnBone), on an entity of its own that is its Actor's body's (Box3D.Part)",
        "string UnrealBoneMet(World world, Entity part)",
        "{",
        "    if (!world.TryGet<Animator.OnBone>(part, out var on) || !world.TryGet<Animator.Animated>(on.animated, out var a)) return \"\";",
        "    return on.bone < a.controller.boneNames.count ? a.controller.boneNames[on.bone] : \"\";",
        "}",
        "",
    };
    static const char *const scales[] = {
        "// One of a class spawned at another scale than its class's (Box3D.MadeAt): by it on every side, as a bone's sides aren't",
        "// its Actor's",
        "event(EarlySpawned) UnrealRescaleOnBone(mut Animator.OnBone on, Box3D.MadeAt made, Transform at)",
        "{",
        "    if (at.localScale == made.scale) return;",
        "    float by = Math.Max(Box3D.Rescaled(at.localScale.x, made.scale.x), Math.Max(Box3D.Rescaled(at.localScale.y, made.scale.y), Box3D.Rescaled(at.localScale.z, made.scale.z)));",
        "    on.at = Box3D.RescaledPlace(on.at, at.localScale, made.scale);",
        "    on.scale = Box3D.RescaledPlace(on.scale, at.localScale, made.scale);",
        "    on.center = on.center * by;",
        "    on.size = on.size * by;",
        "}",
        "",
    };
    static const char *const follows[] = {
        "// A shape on a bone goes by its Actor's scale, which `scale` is, and by it on every side, as a bone's sides aren't its",
        "// Actor's: it's grown from the bone's (`rest`)",
        "void UnrealSizeOnBone(World world, mut Animator.OnBone on)",
        "{",
        "    if (!world.TryGet<Transform>(on.animated, out var at)) return;",
        "    float3 now = Box3D.ScaleOf(world, on.animated, at, true);",
        "    if (Box3D.SameScale(now, on.scale)) return;",
        "    on.rest = on.rest / Math.Max(Box3D.Rescaled(now.x, on.scale.x), Math.Max(Box3D.Rescaled(now.y, on.scale.y), Box3D.Rescaled(now.z, on.scale.z)));",
        "    on.at = Box3D.RescaledPlace(on.at, now, on.scale);",
        "    on.scale = now;",
        "}",
        "",
        "event(EarlySpawned) UnrealRescaleOnBone(mut Animator.OnBone on, World world) { UnrealSizeOnBone(world, on); }",
        "",
        "[After(Animator.AnimatorStages.Step), Before(Animator.FollowBonesBox), Before(Animator.FollowBonesSphere), Before(Animator.FollowBonesCapsule), Before(Animator.FollowBonesHull)]",
        "system UnrealResizeOnBone(mut Animator.OnBone on, World world) { UnrealSizeOnBone(world, on); }",
        "",
    };
    static const char *const switches[] = {
        "// Root motion walks by the capsule's queries, as AddActorWorldOffset does: through all while they're off (UnrealMoveCapsule)",
        "[Before(Animator.AnimatorStages.Step)]",
        "system UnrealWalksAsked(mut Animator.RootMotionWalks walks, UnrealPiece piece)",
        "{",
        "    long meets = piece.enabled % 2 == 0 ? 0 : -1;",
        "    if (walks.meets != meets) walks.meets = meets;",
        "}",
        "",
    };
    if (!l->animator) return;
    if (l->said) sb_put(&l->held, "animator\n"); // The editor bakes its Animation Blueprints (PurrAnimBake.cpp)
    if (l->physics) PUT_LINES(l, bodies);
    if (l->physics && l->resizes) PUT_LINES(l, follows);
    else if (l->physics && l->scales) PUT_LINES(l, scales);
    if (l->physics && l->collider->used) PUT_LINES(l, switches);
    tell_notifies(l);
}
