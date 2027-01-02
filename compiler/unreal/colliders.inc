// An Actor's collision components in simulated code, each turned off and on by itself:
// Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision), and Shield->SetGenerateOverlapEvents(false). Each that a UPROPERTY the code names holds is an entity of its
// own under its Actor's, which says how it is (UPrimitiveComponent in the match), and its shapes, on the Actor's body or its
// Parts, each say whose they are (UnrealPiece). PurrBodies.cpp writes both.
//
// A UPROPERTY that simulated code names nowhere is this machine's alone, and nothing of it is in the match.

static char collision_types[] =
    "UENUM() enum class ECollisionEnabled : uint8 { NoCollision, QueryOnly, PhysicsOnly, QueryAndPhysics };\n";

// Unreal's own classes of them, each of which a pointer may be to
static const char *const collider_names[] = {"UPrimitiveComponent", "UShapeComponent", "UBoxComponent", "USphereComponent", "UCapsuleComponent", "UMeshComponent", "UStaticMeshComponent",
    "USkinnedMeshComponent", "USkeletalMeshComponent"};

static bool is_collider(const type *t)
{
    return t->kind == K_OBJECT && t->of && t->of->collider;
}

static bool holds_collider(const type *t)
{
    if (t->kind == K_MAP && holds_collider(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_collider(t->item);
    return is_collider(t);
}

static void use_colliders(lowering *l)
{
    use(l, l->collider);
    use(l, cpp_find(&l->prog, str_from("ECollisionEnabled")));
    l->physics = true;
}

// A UPROPERTY the match's code names
static void asks_collider(lowering *l, const field *f)
{
    if (!holds_collider(f->type)) return;
    use(l, l->collider); // Bodies and all only once something is asked of its collision
    l->grew |= !f->asked;
    ((field *)(uintptr_t)f)->asked = true;
}

// ---------------------------------------------------------------------------
// How big one is: Box->SetBoxExtent(FVector(50)), Capsule->SetCapsuleHalfHeight(44). Where it is is any component's (scenes.inc)

static const char *const sized_names[] = {"UBoxComponent", "USphereComponent", "UCapsuleComponent"};

// Which of those a pointer's class is, from 1, and 0 for any other's
static int sized_as(const lowering *l, const type *t)
{
    const decl *const d = cpp_find(&l->prog, t->name);
    for (size_t i = 0; i < sizeof sized_names / sizeof *sized_names; i++)
        if (str_eq_c(t->name, sized_names[i]) || (d && derives(&l->prog, d, sized_names[i]))) return (int)i + 1;
    return 0;
}

// What each is asked and told, by the kind of component. `out`: into the two floats it's handed
static const struct {
    const char *name;
    int kind, values;
    bool sets, out;
    const char *purr; // What its value is in Purr, `$` the World and the component, or the function that sets it
    bool vector;
} sizings[] = {
    {"SetBoxExtent", 1, 1, true, false, "UnrealSizeBox", true},
    {"GetUnscaledBoxExtent", 1, 0, false, false, "UnrealSizeOf($)", true},
    {"GetScaledBoxExtent", 1, 0, false, false, "UnrealSizeOf($) * UnrealGrown($)", true},
    {"SetSphereRadius", 2, 1, true, false, "UnrealSizeSphere", false},
    {"GetUnscaledSphereRadius", 2, 0, false, false, "UnrealSizeOf($).x", false},
    {"GetScaledSphereRadius", 2, 0, false, false, "UnrealSizeOf($).x * UnrealShapeScale(UnrealGrown($))", false},
    {"SetCapsuleSize", 3, 2, true, false, "UnrealSizePill", false},
    {"SetCapsuleRadius", 3, 1, true, false, "UnrealSizeRound", false},
    {"SetCapsuleHalfHeight", 3, 1, true, false, "UnrealSizeTall", false},
    {"GetUnscaledCapsuleRadius", 3, 0, false, false, "UnrealSizeOf($).x", false},
    {"GetUnscaledCapsuleHalfHeight", 3, 0, false, false, "UnrealSizeOf($).z", false},
    {"GetUnscaledCapsuleHalfHeight_WithoutHemisphere", 3, 0, false, false, "UnrealStraight(UnrealSizeOf($))", false},
    {"GetScaledCapsuleRadius", 3, 0, false, false, "UnrealPillOf($).x", false},
    {"GetScaledCapsuleHalfHeight", 3, 0, false, false, "UnrealPillOf($).z", false},
    {"GetScaledCapsuleHalfHeight_WithoutHemisphere", 3, 0, false, false, "UnrealStraight(UnrealPillOf($))", false},
    {"GetUnscaledCapsuleSize", 3, 2, false, true, "UnrealSizeOf($)", false},
    {"GetUnscaledCapsuleSize_WithoutHemisphere", 3, 2, false, true, "UnrealWithout(UnrealSizeOf($))", false},
    {"GetScaledCapsuleSize", 3, 2, false, true, "UnrealPillOf($)", false},
    {"GetScaledCapsuleSize_WithoutHemisphere", 3, 2, false, true, "UnrealWithout(UnrealPillOf($))", false},
};

// Whether it sets how big one is
static bool sizes_one(const str n)
{
    for (size_t i = 0; i < sizeof sizings / sizeof *sizings; i++)
        if (sizings[i].sets && str_eq_c(n, sizings[i].name)) return true;
    return false;
}

static void sizes(lowering *l)
{
    if (!l->sizes) l->grew = l->sizes = true;
    if (l->scales) resizes(l); // By the scale it's spawned at
}

// Cast<UBoxComponent>(Which), nullptr where it's another: false for a class whose size the match knows none of
static bool sized_cast(lowering *l, const expr *call, const value v, value *gives)
{
    const int kind = is_collider(v.type) ? sized_as(l, call->type) : 0;
    if (!kind) return false;
    use_colliders(l);
    l->switches = true;
    sizes(l);
    type *const t = NEW(type);
    *t = (type){.kind = K_OBJECT, .of = l->collider, .name = call->type->name};
    *gives = made(text("UnrealSizedAs(%s, %s, %d)", world(l, false), v.s, kind), t);
    return true;
}

// False where `n` is none of them
static bool sizing_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    size_t i = 0;
    while (i < sizeof sizings / sizeof *sizings && !str_eq_c(n, sizings[i].name)) i++;
    if (i == sizeof sizings / sizeof *sizings) return false;
    const int kind = sizings[i].kind, values = sizings[i].values;
    if (sized_as(l, on.type) != kind) {
        SAY(l, call->at, "PUE0007: a " STR_FMT " has no " STR_FMT, STR_ARG(on.type->name), STR_ARG(n));
        NOTE(l, "a %s has it. Give the UPROPERTY that names the component its own class: UPROPERTY() %s* Shield;, or Cast<%s>(Shield)", sized_names[kind - 1], sized_names[kind - 1], sized_names[kind - 1]);
        return *gives = lost(l), true;
    }
    sizes(l);
    if (!takes(l, call, values, values + sizings[i].sets)) return *gives = lost(l), true;
    const char *const from = text("%s, %s", world(l, sizings[i].sets), by_name(l, call->at, on));
    if (sizings[i].sets) {
        const char *const first = arg(l, call, 0, sizings[i].vector ? &t_vec3 : &t_float), *const second = values > 1 ? text(", %s", arg(l, call, 1, &t_float)) : "";
        if (call->args.count > values) { // What it overlaps is the match's to say, at the next step
            const char *const asks = arg(l, call, values, &t_bool);
            if (moves_on(l, call->args.items[values])) put(l, call->at, "_ = %s;", asks);
        }
        put(l, call->at, "%s(%s, %s%s);", sizings[i].purr, from, first, second);
        *gives = made("", &t_void);
        return true;
    }
    sb asks = {0};
    for (const char *c = sizings[i].purr; *c; c++)
        if (*c == '$') sb_put(&asks, from);
        else sb_printf(&asks, "%c", *c);
    if (!sizings[i].out) {
        *gives = (value){.s = asks.data, .type = sizings[i].vector ? &t_vec3 : &t_float, .compound = strchr(asks.data, '*') != NULL};
        return true;
    }
    char *const its = text("purrSize%d", ++l->made);
    put(l, call->at, "float3 %s = %s;", its, asks.data);
    for (int k = 0; k < 2; k++) {
        const expr *const to = call->args.items[k];
        const value a = lower_place(l, to, NULL);
        if (a.type->kind == K_BAD || !can_change(l, to, a)) return *gives = lost(l), true;
        if (a.type->kind != K_FLOAT) {
            SAY(l, to->at, "PUE0005: a float goes here, which it writes the %s to", k ? "half height" : "radius");
            return *gives = lost(l), true;
        }
        write_to(l, a);
        put_change(l, call->at, a, "", text(" = %s.%c", its, k ? 'z' : 'x'));
    }
    *gives = made("", &t_void);
    return true;
}

static const char *const collider_calls[] = {"SetCollisionEnabled", "GetCollisionEnabled", "IsCollisionEnabled", "IsQueryCollisionEnabled", "IsPhysicsCollisionEnabled", "SetGenerateOverlapEvents", "GetGenerateOverlapEvents", "GetOwner"};

// What's seen of one, which only this machine has: SetVisibility, SetMaterial. The rest the match has another way
static bool collider_shows(const str n)
{
    static const char *const matchs[] = {"DestroyComponent", "SetSimulatePhysics", "GetSocketLocation", "GetSocketRotation", "GetSocketTransform", "AttachToComponent", "DetachFromComponent"};
    bool other = str_starts_with_c(n, "SetCollision");
    for (size_t i = 0; i < sizeof matchs / sizeof *matchs; i++) other |= str_eq_c(n, matchs[i]);
    for (size_t i = 0; i < sizeof force_names / sizeof *force_names; i++) other |= str_eq_c(n, force_names[i]);
    return !other;
}

static void say_no_collider(lowering *l, const loc at, const str n)
{
    if (!cut_instead(n) && collider_shows(n) && shows(l, at, n, false)) return;
    SAY(l, at, "PUE0007: a collision component has no " STR_FMT " in simulated code", STR_ARG(n));
    if (cut_instead(n)) {
        NOTE(l, "%s", cut_instead(n));
        return;
    }
    static const named instead[] = {
        {"SetCollisionProfileName", "write what the preset turns on or off, SetCollisionEnabled(ECollisionEnabled::NoCollision), and what the Actor meets by its body: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);"},
        {"SetHiddenInGame", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"SetVisibility", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"DestroyComponent", "write SetCollisionEnabled(ECollisionEnabled::NoCollision), and the match meets nothing of it"},
        {"GetSocketLocation", "name the component that is there and ask for its GetComponentLocation(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"GetSocketRotation", "name the component that is there and ask for its GetComponentRotation(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"GetSocketTransform", "name the component that is there and ask for its GetComponentTransform(). A bone's place is the Purr Animator's: Animator->GetSocketLocation(TEXT(\"hand_r\"))"},
        {"AttachToComponent", "a component stays on the one it's made on: move it there with SetWorldLocationAndRotation, or attach an Actor with AttachToActor"},
        {"DetachFromComponent", "a component stays on the one it's made on: move it with SetWorldLocationAndRotation"},
        {"SetSimulatePhysics", "set the Purr Body's Type in Details: physics moves an Actor by its body"},
    };
    for (size_t i = 0; i < sizeof instead / sizeof *instead; i++)
        if (str_eq_c(n, instead[i].cpp)) {
            NOTE(l, "%s", instead[i].purr);
            return;
        }
    for (size_t i = 0; i < sizeof force_names / sizeof *force_names; i++)
        if (str_eq_c(n, force_names[i])) {
            NOTE(l, "an Actor is one body in the match, its Purr Body: Body->" STR_FMT "(...)", STR_ARG(n));
            return;
        }
    suggestion near = suggest_start(n);
    for (size_t i = 0; i < sizeof collider_calls / sizeof *collider_calls; i++) suggest_consider(&near, str_from(collider_calls[i]));
    for (size_t i = 0; i < sizeof sizings / sizeof *sizings; i++) suggest_consider(&near, str_from(sizings[i].name));
    for (size_t i = 0; i < sizeof placings / sizeof *placings; i++) suggest_consider(&near, str_from(placings[i].name));
    suggest_cuts(&near, OF_SHAPE);
    if (suggest_close(&near)) {
        if (l->said) suggest_note(&near);
    } else if (str_starts_with_c(n, "SetCollision")) NOTE(l, "what the Actor meets is its body's, for all its components: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore)");
    else NOTE(l, "it has SetCollisionEnabled and GetCollisionEnabled, GetComponentLocation and SetRelativeLocation, and its size: SetBoxExtent, SetSphereRadius, SetCapsuleSize. What the Actor meets and how it moves is its Purr Body's: Body->AddImpulse(...). What it shows is changed in Tick or in an ON(..., Local) method");
}

// Shield->SetCollisionEnabled(ECollisionEnabled::QueryOnly) and what asks of it
static value collider_call(lowering *l, const expr *call, const str n, const value on)
{
    value sized;
    if (placing_call(l, call, n, on, &sized)) return use(l, l->collider), sized;
    if (str_eq_c(n, "GetOwner") && takes(l, call, 0, 0)) return owner_of(l, call, on);
    if (cut_call(l, call, n, on, &sized)) return sized;
    use_colliders(l);
    if (str_eq_c(n, "SetGenerateOverlapEvents") && takes(l, call, 1, 1)) {
        l->sets_overlaps = true;
        const char *const e = by_name(l, call->at, on), *const to = arg(l, call, 0, &t_bool);
        put(l, call->at, "UnrealSetOverlaps(%s, %s, %s);", world(l, true), e, to);
        return made("", &t_void);
    }
    if (str_eq_c(n, "GetGenerateOverlapEvents") && takes(l, call, 0, 0)) {
        l->sets_overlaps = true;
        return made(text("UnrealOverlaps(%s, %s)", world(l, false), on.s), &t_bool);
    }
    l->switches = true;
    if (sizing_call(l, call, n, on, &sized)) return sized;
    decl *const how = cpp_find(&l->prog, str_from("ECollisionEnabled"));
    type *const t = NEW(type);
    *t = (type){.kind = K_ENUM, .of = how, .name = how->name};
    if (str_eq_c(n, "SetCollisionEnabled") && takes(l, call, 1, 1)) {
        const expr *a = call->args.items[0];
        if (a->kind == E_SCOPE && str_eq_c(a->scope, "ECollisionEnabled") && (str_eq_c(a->name, "ProbeOnly") || str_eq_c(a->name, "QueryAndProbe"))) {
            SAY(l, a->at, "PUE0005: the match has no " STR_FMT ", a probe of Unreal's own physics", STR_ARG(a->name));
            NOTE(l, "write ECollisionEnabled::QueryOnly: it stops nothing, traces find it, and an ON(Touched) method hears what comes into it");
            return lost(l);
        }
        const type *const given = looked_at(l, a, t).type;
        if (given->kind == K_BOOL) {
            SAY(l, a->at, "PUE0005: this is bool, and an ECollisionEnabled goes here");
            NOTE(l, "write ECollisionEnabled::QueryAndPhysics for on and ECollisionEnabled::NoCollision for off, or bOn ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision");
            return lost(l);
        }
        const char *const e = by_name(l, call->at, on), *const to = arg(l, call, 0, t);
        put(l, call->at, "UnrealSetCollision(%s, %s, int(%s));", world(l, true), e, to);
        return made("", &t_void);
    }
    static const struct {
        const char *name, *asks;
    } bits[] = {{"IsCollisionEnabled", " != 0"}, {"IsQueryCollisionEnabled", " % 2 != 0"}, {"IsPhysicsCollisionEnabled", " >= 2"}};
    for (size_t i = 0; i < sizeof bits / sizeof *bits; i++)
        if (str_eq_c(n, bits[i].name) && takes(l, call, 0, 0)) return (value){.s = text("UnrealCollisionOf(%s, %s)%s", world(l, false), on.s, bits[i].asks), .type = &t_bool, .compound = true};
    if (str_eq_c(n, "GetCollisionEnabled") && takes(l, call, 0, 0)) return made(text("%s(UnrealCollisionOf(%s, %s))", decl_name(l, how), world(l, false), on.s), t);
    for (size_t i = 0; i < sizeof collider_calls / sizeof *collider_calls; i++)
        if (str_eq_c(n, collider_calls[i])) return lost(l); // Given another count of values, which `takes` said
    say_no_collider(l, call->at, n);
    return lost(l);
}

// Of a match whose code sizes one. `R` first: a line only of one that gives an Actor another scale, `G` only of one that moves
// components on their Actors, which may give them another scale too, `H` only of one that doesn't, and `O` only of one where
// something cuts the NavMeshes
static void put_sizes(lowering *l)
{
    static const char *const glue[] = {
        "// What a component's size makes its shapes with: what it is (1 a box, 2 a sphere, 3 a capsule, 0 any other), its own scale in",
        "// the level as it was made, and its Actor's then",
        "component UnrealSized",
        "{",
        "    int kind;",
        "    float3 grown = float3(1, 1, 1);",
        "    float3 scale = float3(1, 1, 1);",
        "}",
        "",
        "// The scale it would have at the one its Actor was made at",
        "Hfloat3 UnrealGrownThen(World world, Entity e, UnrealSized how) { return how.grown; }",
        "Gfloat3 UnrealGrownThen(World world, Entity e, UnrealSized how) { return world.Has<USceneComponent>(e) ? how.scale * UnrealOnActor(world, e).scale : how.grown; }",
        "",
        "Entity UnrealSizedAs(World world, Entity e, int kind) { return world.TryGet<UnrealSized>(e, out var how) && how.kind == kind ? e : default; }",
        "",
        "float3 UnrealSizeOf(World world, Entity e)",
        "{",
        "    return world.Get<UPrimitiveComponent>(Expected(e, \"A component's size was asked for by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\")).Size;",
        "}",
        "",
        "// The scale it has in the level now",
        "float3 UnrealGrown(World world, Entity e)",
        "{",
        "    if (!world.TryGet<UnrealSized>(e, out var how)) return float3(1, 1, 1);",
        "R    if (world.TryGet<Box3D.FollowsScale>(world.Parent(e), out var follows)) return UnrealGrownThen(world, e, how) * follows.scale / how.scale;",
        "    return UnrealGrownThen(world, e, how);",
        "}",
        "",
        "// A sphere's: its shortest axis', as Unreal's GetShapeScale",
        "float UnrealShapeScale(float3 grown)",
        "{",
        "    float3 by = Math.Abs(grown);",
        "    return Math.Min(by.x, Math.Min(by.y, by.z));",
        "}",
        "",
        "float UnrealStraight(float3 pill) { return pill.z - pill.x; }",
        "float3 UnrealWithout(float3 pill) { return float3(pill.x, 0, pill.z - pill.x); }",
        "",
        "float3 UnrealPillOf(World world, Entity e)",
        "{",
        "    float3 size = UnrealSizeOf(world, e);",
        "    float3 by = UnrealGrown(world, e);",
        "    return float3(size.x * Math.Min(by.x, by.y), 0, size.z * by.z);",
        "}",
        "",
        "bool UnrealIsSize(float size) { return size > -1000000000 && size < 1000000000; } // And no number is not",
        "",
        "void UnrealSize(mut World world, Entity e, float3 size)",
        "{",
        "    var was = world.Get<UPrimitiveComponent>(Expected(e, \"A component's size was set by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "    if (!UnrealIsSize(size.x) || !UnrealIsSize(size.y) || !UnrealIsSize(size.z) || was.Size == size || !world.TryGet<UnrealSized>(e, out var how)) return;",
        "    world.Edit<UPrimitiveComponent>(e, now) { now.Size = size; }",
        "    Entity on = world.Parent(e);",
        "    float3 grown = UnrealGrownThen(world, e, how);",
        "    UnrealFitSize(world, on, was.Which, how.kind, size, grown, how.scale);",
        "    if (!world.TryGet<UnrealShapes>(on, out var more)) return;",
        "    foreach (var shape in more.all) UnrealFitSize(world, shape, was.Which, how.kind, size, grown, how.scale);",
        "}",
        "",
        "void UnrealSizeBox(mut World world, Entity e, float3 extent) { UnrealSize(world, e, extent); }",
        "void UnrealSizeSphere(mut World world, Entity e, float radius) { UnrealSize(world, e, float3(radius, 0, 0)); }",
        "// A capsule is as tall as it's wide at least",
        "void UnrealSizePill(mut World world, Entity e, float radius, float half) { UnrealSize(world, e, float3(Math.Max(radius, 0), 0, Math.Max(Math.Max(half, radius), 0))); }",
        "void UnrealSizeRound(mut World world, Entity e, float radius) { UnrealSizePill(world, e, radius, UnrealSizeOf(world, e).z); }",
        "void UnrealSizeTall(mut World world, Entity e, float half) { UnrealSizePill(world, e, UnrealSizeOf(world, e).x, half); }",
        "",
        "float UnrealSide(float extent) { return Math.Max(extent < 0.0001 ? 1 : extent, 0.05) * 2; } // As Unreal has one of no size",
        "",
        "// One of its shapes, sized as Unreal sizes it (FKBoxElem and the others' GetFinalScaled)",
        "void UnrealFitSize(mut World world, Entity shape, long which, int kind, float3 size, float3 grown, float3 scale)",
        "{",
        "    if (!world.TryGet<UnrealPiece>(shape, out var piece) || piece.Which != which) return;",
        "    float3 by = Math.Abs(grown);",
        "R    float3 now = world.TryGet<Box3D.FollowsScale>(shape, out var follows) ? follows.scale : scale;",
        "    if (kind == 1 && world.Has<Box3D.Box>(shape)) world.Edit<Box3D.Box>(shape, box)",
        "    {",
        "        box.size = float3(UnrealSide(size.x), UnrealSide(size.y), UnrealSide(size.z)) * by;",
        "R        float3 at = box.offset;",
        "R        Box3D.SizeBox(box, now, scale);",
        "R        box.offset = at;",
        "    }",
        "    if (kind == 2 && world.Has<Box3D.Sphere>(shape)) world.Edit<Box3D.Sphere>(shape, ball)",
        "    {",
        "        ball.radius = (size.x < 0.0001 ? 0.1 : size.x) * UnrealShapeScale(by);",
        "R        float3 at = ball.offset;",
        "R        Box3D.SizeSphere(ball, now, scale, true);",
        "R        ball.offset = at;",
        "    }",
        "    if (kind == 3 && world.Has<Box3D.Capsule>(shape)) world.Edit<Box3D.Capsule>(shape, pill)",
        "    {",
        "        float half = Math.Max(size.z * by.z, 0.1);",
        "        pill.radius = Math.Min(Math.Max(size.x * Math.Max(by.x, by.y), 0.1), half);",
        "        pill.height = Math.Max((half - pill.radius) * 2, 0.1) + pill.radius * 2;",
        "R        float3 at = pill.offset;",
        "R        Box3D.SizeCapsule(pill, now, scale);",
        "R        pill.offset = at;",
        "    }",
        "}",
        "",
        "C// How tall Match::SetCapsuleHalfHeight made an Actor's own capsule",
        "Cvoid UnrealSaidTall(mut World world, Entity on, float half)",
        "C{",
        "C    if (!world.TryGet<UnrealPiece>(on, out var piece)) return;",
        "C    for (var e = world.FirstChild(on); e != default; e = world.NextSibling(e))",
        "C    {",
        "C        if (!world.TryGet<UPrimitiveComponent>(e, out var its) || its.Which != piece.Which) continue;",
        "C        float tall = Math.Max(half / Math.Max(Math.Abs(UnrealGrown(world, e).z), 0.001), its.Size.x);",
        "C        world.Edit<UPrimitiveComponent>(e, now) { now.Size.z = tall; }",
        "C    }",
        "C}",
        "C",
    };
    for (size_t i = 0; i < sizeof glue / sizeof *glue; i++) {
        const char *line = glue[i];
        bool has = true;
        for (; *line && strchr("RGHC", *line); line++) has &= *line == 'R' ? l->resizes : *line == 'G' ? l->shifts : *line == 'H' ? !l->shifts : l->uses_capsule;
        if (has) put(l, (loc){0}, "%s", line);
    }
}

static void put_colliders(lowering *l, const bool touches)
{
    static const char *const glue[] = {
        "// A collision component the code names, on an entity of its own that is its Actor's child: `Which` of its Actor's it is, and",
        "// its ECollisionEnabled: 1 that queries ask of it, and 2 that it stops what it blocks",
        "Ncomponent UPrimitiveComponent { long Which; int Enabled = 3;$V }",
        "Z// ...with how big it is: a box's half sides, a sphere's radius in x, a capsule's in x and half its height in z",
        "Zcomponent UPrimitiveComponent { long Which; int Enabled = 3; float3 Size;$V }",
        "",
        "// On each of its shapes: whose it is, how it is now (and 4 where queries never ask of it, 8 where it never stops anything), and",
        "// how it answers and what it weighs with all of it on",
        "Xcomponent UnrealPiece { long Which; int enabled = 3; long mask; float density; }",
        "Y// ...and where on it: its place and its turn there, at a scale of 1, and the scale on its Actor it was sized by",
        "Ycomponent UnrealPiece { long Which; int enabled = 3; long mask; float density; float3 at; quaternion turn = quaternion.identity; float3 scale = float3(1, 1, 1); }",
        "",
        "void UnrealSwitch(mut World world, Entity shape, bool off, float density)",
        "{",
        "    if (world.TryGet<Box3D.Box>(shape, out var box) && (box.off != off || box.density != density)) world.Edit<Box3D.Box>(shape, its) { its.off = off; its.density = density; }",
        "    if (world.TryGet<Box3D.Sphere>(shape, out var ball) && (ball.off != off || ball.density != density)) world.Edit<Box3D.Sphere>(shape, its) { its.off = off; its.density = density; }",
        "    if (world.TryGet<Box3D.Capsule>(shape, out var pill) && (pill.off != off || pill.density != density)) world.Edit<Box3D.Capsule>(shape, its) { its.off = off; its.density = density; }",
        "    if (world.TryGet<Box3D.HullCollider>(shape, out var hull) && (hull.off != off || hull.density != density)) world.Edit<Box3D.HullCollider>(shape, its) { its.off = off; its.density = density; }",
        "    if (world.TryGet<Box3D.MeshCollider>(shape, out var mesh) && mesh.off != off) world.Edit<Box3D.MeshCollider>(shape, its) { its.off = off; }",
        "}",
        "",
        "// One shape as its component is now",
        "void UnrealFitPiece(mut World world, Entity shape, UnrealPiece its)",
        "{",
        "    bool asked = its.enabled % 2 != 0 && its.enabled / 4 % 2 == 0;",
        "    bool solid = its.enabled / 2 % 2 != 0 && its.enabled < 8;",
        "    mut long stops = its.mask & 0x3FFFFFFFL;",
        "    mut long sees = (its.mask >> 32) & 0x3FFFFFFFL;",
        "    if (!asked) sees = 0;",
        "    if (!asked) stops = stops & $O;",
        "    long kinds = solid ? 0 : stops & $O; // Asked for by those kinds' channels, and stopping none (UnrealAnswersTo)",
        "    if (!solid) stops = stops & ~$O;",
        "T    if (world.Has<UnrealTwin>(shape))",
        "T    {",
        "T        UnrealSwitch(world, shape, !asked, 0);",
        "T        world.Edit<Box3D.CollisionFilter>(shape, now) { now.mask = sees & $O; }",
        "T        return;",
        "T    }",
        "    long mask = (stops | sees | kinds) == 0 ? 0 : stops | (sees << 32) | (kinds == 0 ? 0 : 0x40000000) | (asked ? 0x4000000000000000 : 0);",
        "    UnrealSwitch(world, shape, !asked && !solid, solid ? its.density : 0);",
        "    world.Edit<Box3D.CollisionFilter>(shape, now) { now.mask = mask; }",
        "}",
        "",
        "void UnrealSetPiece(mut World world, Entity shape, long which, int enabled)",
        "{",
        "    if (!world.TryGet<UnrealPiece>(shape, out var was) || was.Which != which || was.enabled % 4 == enabled) return;",
        "    world.Edit<UnrealPiece>(shape, its) { its.enabled = its.enabled / 4 * 4 + enabled; }",
        "    UnrealFitPiece(world, shape, world.Get<UnrealPiece>(shape));",
        "}",
        "",
        "// Each of a component's shapes, on its Actor's body and on that body's Parts",
        "void UnrealSetPieces(mut World world, Entity on, long which, int enabled)",
        "{",
        "    UnrealSetPiece(world, on, which, enabled);",
        "    if (!world.TryGet<UnrealShapes>(on, out var more)) return;",
        "    foreach (var shape in more.all) UnrealSetPiece(world, shape, which, enabled);",
        "}",
        "",
        "void UnrealSetCollision(mut World world, Entity e, int enabled)",
        "{",
        "    var its = world.Get<UPrimitiveComponent>(Expected(e, \"SetCollisionEnabled was called on a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "    if (its.Enabled == enabled) return;",
        "    world.Edit<UPrimitiveComponent>(e, now) { now.Enabled = enabled; }",
        "    UnrealSetPieces(world, world.Parent(e), its.Which, enabled);",
        "}",
        "",
        "// As Unreal's: none while its whole Actor has none (SetActorEnableCollision)",
        "int UnrealCollisionOf(World world, Entity e)",
        "{",
        "    var its = world.Get<UPrimitiveComponent>(Expected(e, \"A component's collision was asked for by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "    return world.Has<Box3D.Off>(world.Parent(e)) ? 0 : its.Enabled;",
        "}",
        "",
        "V// Whether one generates overlap events: each of its shapes, on its Actor's body and on that body's Parts",
        "Vvoid UnrealSetPieceOverlaps(mut World world, Entity shape, long which, bool on)",
        "V{",
        "V    if (!world.TryGet<UnrealPiece>(shape, out var piece) || piece.Which != which) return;",
        "V    if (world.TryGet<Box3D.CollisionFilter>(shape, out var was) && was.unheard == on) world.Edit<Box3D.CollisionFilter>(shape, its) { its.unheard = !on; }",
        "V}",
        "V",
        "Vvoid UnrealSetOverlaps(mut World world, Entity e, bool on)",
        "V{",
        "V    var its = world.Get<UPrimitiveComponent>(Expected(e, \"SetGenerateOverlapEvents was called on a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\"));",
        "V    if (its.Overlaps == on) return;",
        "V    world.Edit<UPrimitiveComponent>(e, now) { now.Overlaps = on; }",
        "V    UnrealSetPieceOverlaps(world, world.Parent(e), its.Which, on);",
        "V    if (!world.TryGet<UnrealShapes>(world.Parent(e), out var more)) return;",
        "V    foreach (var shape in more.all) UnrealSetPieceOverlaps(world, shape, its.Which, on);",
        "V}",
        "V",
        "Vbool UnrealOverlaps(World world, Entity e)",
        "V{",
        "V    return world.Get<UPrimitiveComponent>(Expected(e, \"A component's Generate Overlap Events was asked for by a pointer to no component of the match's. Check that the UPROPERTY it's from holds one of the Actor's own, in Details or in its constructor.\")).Overlaps;",
        "V}",
        "V",
        "// The Parts of an Actor that just spawned are there after its first lines ran, which may have turned one off",
        "event(EarlySpawned) UnrealFitPart(UnrealPiece its, Box3D.Part part, mut World world)",
        "{",
        "    for (var e = world.FirstChild(part.of); e != default; e = world.NextSibling(e))",
        "M        if (world.TryGet<UPrimitiveComponent>(e, out var now) && now.Which == its.Which) UnrealSetPiece(world, this, its.Which, now.Enabled);",
        "Q    {",
        "Q        if (!world.TryGet<UPrimitiveComponent>(e, out var now) || now.Which != its.Which) continue;",
        "Q        UnrealSetPiece(world, this, its.Which, now.Enabled);",
        "V        UnrealSetPieceOverlaps(world, this, its.Which, now.Overlaps);",
        "Z        if (world.TryGet<UnrealSized>(e, out var how) && how.kind != 0) UnrealFitSize(world, this, now.Which, how.kind, now.Size, UnrealGrownThen(world, e, how), how.scale);",
        "Y        if (world.Has<USceneComponent>(e)) UnrealCarryShape(world, this, part.of, now.Which, UnrealOnActor(world, e));",
        "Q    }",
        "}",
        "",
    };
    if (!l->collider->used) return;
    if (l->said && l->switches) sb_put(&l->held, "switches\n"); // So one with no collision has it ready, off
    if (l->said && l->sets_overlaps) sb_put(&l->held, "overlaps\n"); // ...and one with no overlap events the sensor that goes beside it
    put_filter_lines(l, glue, sizeof glue / sizeof *glue, touches);
    if (l->sizes) put_sizes(l);
}
