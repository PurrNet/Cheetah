// Where a component of an Actor's is, in simulated code: Muzzle->GetComponentLocation(), Hinge->SetRelativeRotation(Turn). Each
// that a UPROPERTY the code names holds is an entity of its own under its Actor's (USceneComponent in the match), with its
// place on the one it's attached to, which is one too, up to the Actor's root, whose place is the Actor's. PurrScenes.cpp
// writes them. What meets something in the match and is attached to one goes where it does (UnrealCarry).
//
// A collision component is one of these as well, with what colliders.inc has of it. A UPROPERTY that simulated code names
// nowhere is this machine's alone, and nothing of it is in the match.

// Unreal's own classes that have a place and no collision that the match has
static const char *const scene_names[] = {"USceneComponent", "UArrowComponent", "UAudioComponent", "UBillboardComponent", "UCameraComponent", "UCineCameraComponent", "UCameraShakeSourceComponent", "UChildActorComponent",
    "UDecalComponent", "UDirectionalLightComponent", "UExponentialHeightFogComponent", "UForceFeedbackComponent", "UFXSystemComponent", "UGroomComponent", "ULevelInstanceComponent", "ULightComponent", "ULightComponentBase", "ULocalLightComponent",
    "UMaterialBillboardComponent", "UMotionControllerComponent", "UNiagaraComponent", "UParticleSystemComponent", "UPhysicsSpringComponent", "UPhysicsThrusterComponent", "UPointLightComponent", "UPostProcessComponent",
    "URadialForceComponent", "URectLightComponent", "USceneCaptureComponent", "USceneCaptureComponent2D", "USceneCaptureComponentCube", "USkyLightComponent", "USplineComponent", "USpotLightComponent", "USpringArmComponent",
    "UStereoLayerComponent", "UTextRenderComponent", "UVectorFieldComponent", "UWidgetComponent", "UWidgetInteractionComponent"};

static bool is_scene(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->scene;
}

// A component's that the match has where its code names it: one of these, a collision component, a Nav Modifier or a smart link
static bool holds_placed(const type *t)
{
    if (t->kind == K_MAP && holds_placed(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_placed(t->item);
    return is_scene(t) || is_collider(t) || is_modifier(t) || is_smart(t);
}

// What it's called in what's said of it
static const char *placed_kind(const type *t)
{
    return holds_modifier(t) ? "Nav Modifier" : holds_smart(t) ? "smart link" : holds_collider(t) ? "collision component" : "component";
}

static void use_scenes(lowering *l)
{
    use(l, l->scene);
    if (!l->places) l->grew = l->places = l->uses_rotation = true;
}

// A UPROPERTY the match's code names
static void asks_scene(lowering *l, const field *f)
{
    if (!holds_placed(f->type) || holds_collider(f->type) || holds_modifier(f->type) || holds_smart(f->type)) return;
    use_scenes(l);
    l->grew |= !f->asked;
    ((field *)(uintptr_t)f)->asked = true;
}

// ---------------------------------------------------------------------------
// What one is asked and told

enum { GIVES, TAKES };
static const struct placing {
    const char *name;
    int how;
    const char *takes; // A letter each: v an FVector, q a turn, t an FTransform
    int moves;         // How it moves comes after: 1 bSweep and the rest (moved_how), 0 nothing
    const char *purr;  // What it gives, `$` the World, the component and where its Actor stands, `%` without the last. Or the functions that set it
    const type *gives; // NULL: an FTransform
} placings[] = {
    {"GetComponentLocation", GIVES, "", 0, "UnrealSpotOf($).at", &t_vec3},
    {"GetComponentQuat", GIVES, "", 0, "UnrealSpotOf($).turn", &t_quat},
    {"GetComponentRotation", GIVES, "", 0, "UnrealSpotOf($).turn", &t_turn},
    {"GetComponentScale", GIVES, "", 0, "UnrealSpotOf($).scale", &t_vec3},
    {"GetComponentTransform", GIVES, "", 0, "UnrealSpotOf($)", NULL},
    {"GetComponentToWorld", GIVES, "", 0, "UnrealSpotOf($)", NULL},
    {"GetForwardVector", GIVES, "", 0, "Math.Rotate(UnrealSpotOf($).turn, float3(1, 0, 0))", &t_vec3},
    {"GetRightVector", GIVES, "", 0, "Math.Rotate(UnrealSpotOf($).turn, float3(0, 1, 0))", &t_vec3},
    {"GetUpVector", GIVES, "", 0, "Math.Rotate(UnrealSpotOf($).turn, float3(0, 0, 1))", &t_vec3},
    {"GetRelativeLocation", GIVES, "", 0, "UnrealPlaceOf(%).at", &t_vec3},
    {"GetRelativeRotation", GIVES, "", 0, "UnrealPlaceOf(%).turn", &t_turn},
    {"GetRelativeScale3D", GIVES, "", 0, "UnrealPlaceOf(%).scale", &t_vec3},
    {"GetRelativeTransform", GIVES, "", 0, "UnrealPlaceOf(%)", NULL},
    {"SetRelativeLocation", TAKES, "v", 1, "UnrealPutAt", NULL},
    {"SetRelativeRotation", TAKES, "q", 1, "UnrealPutTurn", NULL},
    {"SetRelativeLocationAndRotation", TAKES, "vq", 1, "UnrealPutAt UnrealPutTurn", NULL},
    {"SetRelativeScale3D", TAKES, "v", 0, "UnrealPutScale", NULL},
    {"SetRelativeTransform", TAKES, "t", 1, "UnrealPutAt UnrealPutTurn UnrealPutScale", NULL},
    {"AddRelativeLocation", TAKES, "v", 1, "UnrealAddAt", NULL},
    {"AddRelativeRotation", TAKES, "q", 1, "UnrealAddTurn", NULL},
    {"AddLocalOffset", TAKES, "v", 1, "UnrealAddLocalAt", NULL},
    {"AddLocalRotation", TAKES, "q", 1, "UnrealAddLocalTurn", NULL},
    {"SetWorldLocation", TAKES, "v", 1, "UnrealPutWorldAt", NULL},
    {"SetWorldRotation", TAKES, "q", 1, "UnrealPutWorldTurn", NULL},
    {"SetWorldLocationAndRotation", TAKES, "vq", 1, "UnrealPutWorldAt UnrealPutWorldTurn", NULL},
    {"SetWorldScale3D", TAKES, "v", 0, "UnrealPutWorldScale", NULL},
    {"SetWorldTransform", TAKES, "t", 1, "UnrealPutWorldAt UnrealPutWorldTurn UnrealPutWorldScale", NULL},
    {"AddWorldOffset", TAKES, "v", 1, "UnrealAddWorldAt", NULL},
    {"AddWorldRotation", TAKES, "q", 1, "UnrealAddWorldTurn", NULL},
};

static const struct placing *placing_of(const str n)
{
    for (size_t i = 0; i < sizeof placings / sizeof *placings; i++)
        if (str_eq_c(n, placings[i].name)) return &placings[i];
    return NULL;
}

// `purr` with what each `$` and `%` stands for
static char *asked_of(const char *purr, const char *full, const char *bare)
{
    sb out = {0};
    for (const char *c = purr; *c; c++)
        if (*c == '$' || *c == '%') sb_put(&out, *c == '$' ? full : bare);
        else sb_putn(&out, c, 1);
    return out.data;
}

// ...and where it is now is the match's to change
static void shifts(lowering *l)
{
    if (!l->shifts) l->grew = l->shifts = true;
    if (l->scales) resizes(l); // What it carries is sized by the scale its Actor is spawned at
}

// Muzzle->GetComponentLocation() and the rest, a collision component's too. False where `n` is none of them
static bool placing_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    const struct placing *const p = placing_of(n);
    if (!p) return false;
    const int count = (int)strlen(p->takes);
    bool jump = false;
    if (p->moves ? !moved_how(l, call, n, count, &jump) : !takes(l, call, count, count)) return *gives = lost(l), true;
    use_scenes(l);
    const bool world_place = strchr(p->purr, '$') || strstr(p->purr, "World");
    if (world_place && too_late(l, call->at, NULL, n, true)) return *gives = lost(l), true;
    const char *const e = by_name(l, call->at, on), *const stands = world_place ? stands_here(l) : "";
    if (p->how == GIVES) {
        const char *const bare = text("%s, %s", world(l, false), e);
        char *const s = asked_of(p->purr, text("%s, %s", bare, stands), bare);
        if (p->gives == &t_turn) *gives = turn_made(l, s);
        else if (p->gives) *gives = (value){.s = s, .type = p->gives};
        else {
            const char *const its = text("purrSpot%d", ++l->made);
            put(l, call->at, "UnrealSpot %s = %s;", its, s);
            *gives = transform_of(l, text("%s.at", its), text("%s.turn", its), text("%s.scale", its));
        }
        return true;
    }
    shifts(l);
    if (strstr(p->purr, "Scale")) resizes(l);
    const char *to[3] = {0};
    if (*p->takes == 't') {
        const char *const whole = text("purrTo%d", ++l->made), *const what = arg(l, call, 0, transform_type(l));
        put(l, call->at, "%s %s = %s;", type_name(l, transform_type(l), call->at), whole, what);
        to[0] = text("%s.Translation", whole), to[1] = text("%s.Rotation", whole), to[2] = text("%s.Scale3D", whole);
    } else {
        for (int i = 0; i < count; i++) {
            to[i] = arg(l, call, i, p->takes[i] == 'v' ? &t_vec3 : &t_quat);
            if (count < 2) continue;
            const char *const kept = text("purrTo%d", ++l->made); // Worked out before the first of the two moves it
            put(l, call->at, "%s %s = %s;", p->takes[i] == 'v' ? "float3" : "quaternion", kept, to[i]);
            to[i] = kept;
        }
    }
    int k = 0;
    for (const char *f = p->purr; *f; k++) {
        const int len = (int)strcspn(f, " ");
        put(l, call->at, "%.*s(%s, %s, %s%s%s);", len, f, world(l, true), e, world_place ? stands : "", world_place ? ", " : "", to[k]);
        f += len + (f[len] == ' ');
    }
    if (jump) put(l, call->at, "%s.Snap();", e);
    *gives = made("", &t_void);
    return true;
}

static value owner_of(lowering *l, const expr *call, const value on)
{
    const value owner = made(text("%s.Parent(%s)", world(l, false), on.s), pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))));
    if (!call->type || !call->type->of || !call->type->of->simulated) return owner;
    return seen_as(l, by_name(l, call->at, owner), call->type->of, call->at);
}

// What one shows or plays, which only this machine has. The rest the match has another way, or it's a slip of the pen
static bool scene_shows(const str n)
{
    static const char *const matchs[] = {"DestroyComponent", "AttachToComponent", "SetupAttachment", "DetachFromComponent", "GetSocketLocation", "GetSocketRotation", "GetSocketTransform", "GetAttachParent", "GetChildComponent",
        "SetAbsolute", "SetSimulatePhysics"};
    bool other = str_starts_with_c(n, "SetCollision");
    for (size_t i = 0; i < sizeof matchs / sizeof *matchs; i++) other |= str_eq_c(n, matchs[i]);
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof placings / sizeof *placings; i++) suggest_consider(&near, str_from(placings[i].name));
    return !other && !suggest_close(&near);
}

static void say_no_scene(lowering *l, const loc at, const type *t, const str n)
{
    if (scene_shows(n) && shows(l, at, n, false)) return;
    SAY(l, at, "PUE0007: a component has no " STR_FMT " in simulated code: the match has where it is", STR_ARG(n));
    static const named instead[] = {
        {"SetHiddenInGame", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"SetVisibility", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"Activate", "what it plays or shows is this machine's: write it in a VIEW_CALL the match calls, or in an ON(..., Local) method"},
        {"Play", "what it plays or shows is this machine's: write it in a VIEW_CALL the match calls, or in an ON(..., Local) method"},
        {"DestroyComponent", "an Actor of the match keeps its components: hide it in Tick by what a UPROPERTY says"},
        {"AttachToComponent", "a component stays on the one it's made on: move it there with SetWorldLocationAndRotation, or attach an Actor with AttachToActor"},
        {"DetachFromComponent", "a component stays on the one it's made on: move it with SetWorldLocationAndRotation"},
        {"SetupAttachment", "what it's attached to is set in the constructor"},
        {"GetSocketLocation", "name the component that is there and ask for its GetComponentLocation(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"GetSocketRotation", "name the component that is there and ask for its GetComponentRotation(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"GetSocketTransform", "name the component that is there and ask for its GetComponentTransform(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"GetAttachParent", "name that component in a UPROPERTY of its own. The Actor it's on is GetOwner()"},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) {
            NOTE(l, "%s", instead[i].purr);
            return;
        }
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof placings / sizeof *placings; i++) suggest_consider(&near, str_from(placings[i].name));
    if (str_starts_with_c(n, "SetCollision")) NOTE(l, "a " STR_FMT " meets nothing in the match. Give a UPROPERTY of a collision component its own class: UPROPERTY() UBoxComponent* Shield;", STR_ARG(t->name));
    else if (suggest_close(&near)) {
        if (l->said) suggest_note(&near);
    } else NOTE(l, "it has GetComponentLocation, GetComponentRotation, GetForwardVector, SetRelativeLocation, SetRelativeRotation, SetWorldLocation and the rest that say where it is. What it shows is changed in Tick or in an ON(..., Local) method");
}

// Light->SetIntensity(5) in a method that's this machine's to run: nothing of the light is asked of the match, so it's as if
// the match's code didn't name it. False where that's not what it is
static bool only_shown(lowering *l, const expr *on, const loc at, const str n)
{
    const bool own = on->kind == E_NAME || (on->kind == E_MEMBER && on->a->kind == E_THIS);
    const field *const f = own && l->m && l->m->owner && !find_local(l, on->name) ? field_of(l->m->owner, on->name, NULL) : NULL;
    if (!f || !is_scene(f->type) || placing_of(n) || str_eq_c(n, "GetOwner") || str_eq_c(n, "Get")) return false;
    if (!scene_shows(n) || !shows(l, on->at, on->name, false)) say_no_scene(l, at, f->type, n);
    return true;
}

static value scene_call(lowering *l, const expr *call, const str n, const value on)
{
    use_scenes(l);
    value v;
    if (placing_call(l, call, n, on, &v)) return v;
    if (str_eq_c(n, "GetOwner") && takes(l, call, 0, 0)) return owner_of(l, call, on);
    if (!str_eq_c(n, "GetOwner")) say_no_scene(l, call->at, on.type, n);
    return lost(l);
}

// ---------------------------------------------------------------------------
// The Purr of it

static void put_stands(lowering *l)
{
    static const char *const glue[] = {
        "// Where an Actor stands: the one whose method asks, as that has left it so far",
        "struct UnrealStands { Entity who; float3 at; quaternion turn = quaternion.identity; float3 scale = float3(1, 1, 1); }",
        "",
        "UnrealStands UnrealStandsAt(World world, Entity e, UnrealStands self)",
        "{",
        "    if (e != default && e == self.who) return self;",
        "    if (!world.TryGet<Transform>(e, out var its)) return UnrealStands { };",
        "    float4x4 on = world.LocalToWorld(e);",
        "    float3 signs = world.ParentFlips(e);",
        "    float3 size = float3(Math.Length(on.c0.xyz), Math.Length(on.c1.xyz), Math.Length(on.c2.xyz));",
        "    return UnrealStands { who = e, at = on.c3.xyz, turn = UnrealTurned(world.ParentTurn(e), signs, its.localRotation), scale = signs * UnrealFlips(its.localScale) * size };",
        "}",
        "",
    };
    PUT_LINES(l, glue);
}

// Before put_physics, whose shapes say which component each is of. `@` first: only where an Actor or a component may be given
// another scale, and `!` only where none is
static void put_scenes(lowering *l)
{
    static const char *const glue[] = {
        "// A component of an Actor's the code names, on an entity of its own that is its Actor's child: `Which` of its Actor's it is, and",
        "// its place on the one it's attached to, none for its Actor's root. `Kept` says why its place isn't code's to set: 1 it's the",
        "// root itself, 2 it carries what stays where it is.",
        "component USceneComponent { long Which; Entity On; float3 At; quaternion Turn = quaternion.identity; float3 Scale = float3(1, 1, 1); int Kept; }",
        "",
        "struct UnrealSpot { float3 at; quaternion turn = quaternion.identity; float3 scale = float3(1, 1, 1); }",
        "",
        "// One's place on the Actor, whose own scale isn't in it",
        "UnrealSpot UnrealOnActor(World world, Entity e)",
        "{",
        "    var its = world.Get<USceneComponent>(e);",
        "    mut var on = UnrealSpot { at = its.At, turn = its.Turn, scale = its.Scale };",
        "    mut Entity up = its.On;",
        "    while (world.TryGet<USceneComponent>(up, out var above))",
        "    {",
        "        on.at = above.At + Math.Rotate(above.Turn, above.Scale * on.at);",
        "        on.turn = UnrealTurned(above.Turn, UnrealFlips(above.Scale), on.turn);",
        "        on.scale = above.Scale * on.scale;",
        "        up = above.On;",
        "    }",
        "    return on;",
        "}",
        "",
        "// ...and in the level",
        "UnrealSpot UnrealSpotOf(World world, Entity e, UnrealStands self)",
        "{",
        "    _ = world.Get<USceneComponent>(Expected(e, \"A component's place was asked for by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "    var by = UnrealStandsAt(world, world.Parent(e), self);",
        "    var on = UnrealOnActor(world, e);",
        "    return UnrealSpot { at = by.at + Math.Rotate(by.turn, by.scale * on.at), turn = Math.Normalize(UnrealTurned(by.turn, UnrealFlips(by.scale), on.turn)), scale = by.scale * on.scale };",
        "}",
        "",
        "Entity UnrealPlaced(World world, Entity e) { return world.TryGet<USceneComponent>(e, out var its) && its.Kept == 1 ? default : e; }",
        "",
        "// ...and on what it's attached to",
        "UnrealSpot UnrealPlaceOf(World world, Entity e)",
        "{",
        "    var its = world.Get<USceneComponent>(Expected(UnrealPlaced(world, e), \"Where a component is on what it's attached to was asked of one that has no such place in the match: a null one, or its Actor's root (GetActorLocation says where that is).\"));",
        "    return UnrealSpot { at = its.At, turn = its.Turn, scale = its.Scale };",
        "}",
        "",
    };
    static const char *const moves[] = {
        "Entity UnrealMovable(World world, Entity e) { return world.TryGet<USceneComponent>(e, out var its) && its.Kept != 0 ? default : e; }",
        "",
        "bool UnrealIsPlace(float3 v) { return Math.Abs(v.x) < 1000000000 && Math.Abs(v.y) < 1000000000 && Math.Abs(v.z) < 1000000000; } // And no number is not",
        "",
        "void UnrealPutOn(mut World world, Entity e, UnrealSpot to)",
        "{",
        "    var was = world.Get<USceneComponent>(Expected(UnrealMovable(world, e), \"A component was moved that the match can't move: a null one, its Actor's root (SetActorLocation and SetActorRotation move that), or one that is or carries a Skeletal Mesh that a Purr Animator plays or that has collision on its bones, a Purr Wheel or a Physics Constraint, which stay where they are on the Actor.\"));",
        "    if (!UnrealIsPlace(to.at) || !UnrealIsPlace(to.scale) || !UnrealIsPlace(to.turn.value.xyz) || !(Math.Abs(to.turn.value.w) < 1000000000)) return;",
        "    if (was.At == to.at && was.Turn.value == to.turn.value && was.Scale == to.scale) return;",
        "    world.Edit<USceneComponent>(e, now)",
        "    {",
        "        now.At = to.at;",
        "        now.Turn = to.turn;",
        "        now.Scale = to.scale;",
        "    }",
        "#    UnrealCarry(world, e);",
        "*    UnrealFitCuts(world, world.Parent(e));",
        "}",
        "",
        "UnrealSpot UnrealWas(World world, Entity e)",
        "{",
        "    return world.TryGet<USceneComponent>(e, out var its) ? UnrealSpot { at = its.At, turn = its.Turn, scale = its.Scale } : UnrealSpot { };",
        "}",
        "",
        "// What it's attached to, in the level",
        "UnrealSpot UnrealAbove(World world, Entity e, UnrealStands self)",
        "{",
        "    if (world.TryGet<USceneComponent>(e, out var its) && its.On != default) return UnrealSpotOf(world, its.On, self);",
        "    var by = UnrealStandsAt(world, world.Parent(e), self);",
        "    return UnrealSpot { at = by.at, turn = by.turn, scale = by.scale };",
        "}",
        "",
        "float3 UnrealBy(float3 a, float3 b) { return float3(b.x == 0 ? 0 : a.x / b.x, b.y == 0 ? 0 : a.y / b.y, b.z == 0 ? 0 : a.z / b.z); }",
        "",
        "void UnrealPutAt(mut World world, Entity e, float3 at) { var was = UnrealWas(world, e); UnrealPutOn(world, e, UnrealSpot { at = at, turn = was.turn, scale = was.scale }); }",
        "void UnrealPutTurn(mut World world, Entity e, quaternion turn) { var was = UnrealWas(world, e); UnrealPutOn(world, e, UnrealSpot { at = was.at, turn = Math.Normalize(turn), scale = was.scale }); }",
        "void UnrealPutScale(mut World world, Entity e, float3 scale) { var was = UnrealWas(world, e); UnrealPutOn(world, e, UnrealSpot { at = was.at, turn = was.turn, scale = scale }); }",
        "void UnrealAddAt(mut World world, Entity e, float3 by) { UnrealPutAt(world, e, UnrealWas(world, e).at + by); }",
        "void UnrealAddTurn(mut World world, Entity e, quaternion by) { UnrealPutTurn(world, e, Math.Mul(by, UnrealWas(world, e).turn)); }",
        "void UnrealAddLocalAt(mut World world, Entity e, float3 by) { var was = UnrealWas(world, e); UnrealPutAt(world, e, was.at + Math.Rotate(was.turn, by)); }",
        "void UnrealAddLocalTurn(mut World world, Entity e, quaternion by) { UnrealPutTurn(world, e, Math.Mul(UnrealWas(world, e).turn, by)); }",
        "",
        "void UnrealPutWorldAt(mut World world, Entity e, UnrealStands self, float3 at)",
        "{",
        "    var above = UnrealAbove(world, e, self);",
        "    UnrealPutAt(world, e, UnrealBy(Math.Rotate(Math.Inverse(above.turn), at - above.at), above.scale));",
        "}",
        "",
        "void UnrealPutWorldTurn(mut World world, Entity e, UnrealStands self, quaternion turn)",
        "{",
        "    var above = UnrealAbove(world, e, self);",
        "    UnrealPutTurn(world, e, UnrealTurnedUnder(above.turn, UnrealFlips(above.scale), turn));",
        "}",
        "void UnrealPutWorldScale(mut World world, Entity e, UnrealStands self, float3 scale) { UnrealPutScale(world, e, UnrealBy(scale, UnrealAbove(world, e, self).scale)); }",
        "void UnrealAddWorldAt(mut World world, Entity e, UnrealStands self, float3 by) { UnrealPutWorldAt(world, e, self, UnrealSpotOf(world, e, self).at + by); }",
        "void UnrealAddWorldTurn(mut World world, Entity e, UnrealStands self, quaternion by) { UnrealPutWorldTurn(world, e, self, Math.Mul(by, UnrealSpotOf(world, e, self).turn)); }",
        "",
    };
    static const char *const carries[] = {
        "// Its shapes, and those of what's attached to it, go where it does: each is put by its rest place on its component (UnrealPiece),",
        "// so however often one moves nothing drifts",
        "void UnrealCarry(mut World world, Entity e)",
        "{",
        "    Entity on = world.Parent(e);",
        "    for (var one = world.FirstChild(on); one != default; one = world.NextSibling(one))",
        "    {",
        "        if (!world.TryGet<UPrimitiveComponent>(one, out var its) || !world.Has<USceneComponent>(one)) continue;",
        "        mut Entity up = one;",
        "        while (up != e && world.TryGet<USceneComponent>(up, out var above)) up = above.On;",
        "        if (up != e) continue;",
        "        var spot = UnrealOnActor(world, one);",
        "        UnrealCarryShape(world, on, on, its.Which, spot);",
        "        if (!world.TryGet<UnrealShapes>(on, out var more)) continue;",
        "        foreach (var shape in more.all) UnrealCarryShape(world, shape, on, its.Which, spot);",
        "    }",
        "}",
        "",
        "void UnrealCarryShape(mut World world, Entity shape, Entity actor, long which, UnrealSpot on)",
        "{",
        "    if (!world.TryGet<UnrealPiece>(shape, out var piece) || piece.Which != which) return;",
        "@    float3 whole = world.TryGet<Box3D.FollowsScale>(shape, out var follows) ? follows.scale : float3(1, 1, 1);",
        "!|    float3 whole = world.TryGet<Transform>(actor, out var its) ? its.localScale : float3(1, 1, 1);",
        "!&    float3 whole = UnrealScaleIn(world, actor);",
        "    quaternion stands = UnrealMirrored(UnrealFlips(whole), on.turn);",
        "    float3 at = whole * on.at + Math.Rotate(stands, whole * on.scale * piece.at);",
        "    quaternion turn = Math.Normalize(UnrealTurned(stands, UnrealFlips(whole * on.scale), piece.turn));",
        "@    float3 was = piece.scale;",
        "@    float3 now = Box3D.Scalable(on.scale);",
        "    if (world.Has<Box3D.Box>(shape)) world.Edit<Box3D.Box>(shape, box)",
        "    {",
        "@        if (now != was) Box3D.SizeBox(box, now, was);",
        "        box.offset = at;",
        "        box.rotation = turn;",
        "    }",
        "    if (world.Has<Box3D.Sphere>(shape)) world.Edit<Box3D.Sphere>(shape, ball)",
        "    {",
        "@        if (now != was) Box3D.SizeSphere(ball, now, was, true);",
        "        ball.offset = at;",
        "    }",
        "    if (world.Has<Box3D.Capsule>(shape)) world.Edit<Box3D.Capsule>(shape, pill)",
        "    {",
        "@        pill.rotation = piece.turn; // Sized along its component's axes",
        "@        if (now != was) Box3D.SizeCapsule(pill, now, was);",
        "        pill.offset = at;",
        "        pill.rotation = turn;",
        "    }",
        "    if (world.Has<Box3D.HullCollider>(shape)) world.Edit<Box3D.HullCollider>(shape, hull)",
        "    {",
        "@        if (now != was) hull.moveScale = hull.moveScale * now / was;",
        "        hull.moveOffset = at;",
        "        hull.moveRotation = turn;",
        "    }",
        "    if (world.Has<Box3D.MeshCollider>(shape)) world.Edit<Box3D.MeshCollider>(shape, mesh)",
        "    {",
        "@        if (now != was) mesh.scale = mesh.scale * now / was;",
        "        mesh.offset = at / mesh.moveScale;",
        "        mesh.rotation = turn;",
        "    }",
        "@    if (now != was) world.Edit<UnrealPiece>(shape, its) { its.scale = now; }",
        "}",
        "",
    };
    if (!l->places) return;
    if (l->shifts && l->physics) use_colliders(l); // What's attached to one that moves goes with it, whether or not the code names it
    if (l->said) sb_put(&l->held, l->shifts ? "places\nshifts\n" : "places\n"); // So each it names says where it is (PurrScenes.cpp)
    PUT_LINES(l, glue);
    if (l->shifts) PUT_LINES(l, moves);
    if (l->shifts && l->physics) PUT_LINES(l, carries);
    if (!l->constraint->used) put_stands(l);
    if (!l->physics && l->collider->used) {
        put(l, (loc){0}, "component UPrimitiveComponent { long Which; int Enabled; } // A pointer to a collision component, whose place alone is asked for");
        put(l, (loc){0}, "");
    }
}
