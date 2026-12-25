// An Actor's collision components in simulated code, each turned off and on by itself:
// Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision). Each that a UPROPERTY the code names holds is an entity of its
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
    use_colliders(l);
    l->grew |= !f->asked;
    ((field *)(uintptr_t)f)->asked = true;
}

static const char *const collider_calls[] = {"SetCollisionEnabled", "GetCollisionEnabled", "IsCollisionEnabled", "IsQueryCollisionEnabled", "IsPhysicsCollisionEnabled", "GetOwner"};

static void say_no_collider(lowering *l, const loc at, const str n)
{
    SAY(l, at, "PUE0007: a collision component has no " STR_FMT " in simulated code", STR_ARG(n));
    static const named instead[] = {
        {"SetCollisionProfileName", "write what the preset turns on or off, SetCollisionEnabled(ECollisionEnabled::NoCollision), and what the Actor meets by its body: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);"},
        {"SetGenerateOverlapEvents", "write SetCollisionEnabled(ECollisionEnabled::PhysicsOnly), which no Touched is heard of and no trace finds"},
        {"SetHiddenInGame", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"SetVisibility", "what's seen of it is this machine's: write it in Tick or in an ON(..., Local) method"},
        {"DestroyComponent", "write SetCollisionEnabled(ECollisionEnabled::NoCollision), and the match meets nothing of it"},
        {"GetComponentLocation", "write GetActorLocation(), and add where it is on the Actor: GetActorLocation() + GetActorQuat().RotateVector(FVector(0, 0, 50))"},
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
    if (suggest_close(&near)) {
        if (l->said) suggest_note(&near);
    } else if (str_starts_with_c(n, "SetCollision")) NOTE(l, "what the Actor meets is its body's, for all its components: Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore)");
    else NOTE(l, "it has SetCollisionEnabled and GetCollisionEnabled. What the Actor meets and how it moves is its Purr Body's: Body->AddImpulse(...). What it shows is changed in Tick or in an ON(..., Local) method");
}

// Shield->SetCollisionEnabled(ECollisionEnabled::QueryOnly) and what asks of it
static value collider_call(lowering *l, const expr *call, const str n, const value on)
{
    use_colliders(l);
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
    if (str_eq_c(n, "GetOwner") && takes(l, call, 0, 0)) {
        const value owner = made(text("%s.Parent(%s)", world(l, false), on.s), pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))));
        if (!call->type || !call->type->of || !call->type->of->simulated) return owner;
        return seen_as(l, by_name(l, call->at, owner), call->type->of);
    }
    for (size_t i = 0; i < sizeof collider_calls / sizeof *collider_calls; i++)
        if (str_eq_c(n, collider_calls[i])) return lost(l); // Given another count of values, which `takes` said
    say_no_collider(l, call->at, n);
    return lost(l);
}

static void put_colliders(lowering *l, const bool touches)
{
    static const char *const glue[] = {
        "// A collision component the code names, on an entity of its own that is its Actor's child: `Which` of its Actor's it is, and",
        "// its ECollisionEnabled: 1 that queries ask of it, and 2 that it stops what it blocks",
        "component UPrimitiveComponent { long Which; int Enabled = 3; }",
        "",
        "// On each of its shapes: whose it is, how it is now, and how it answers and what it weighs with all of it on",
        "component UnrealPiece { long Which; int enabled = 3; long mask; float density; }",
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
        "    bool asked = its.enabled % 2 != 0;",
        "    bool solid = its.enabled >= 2;",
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
        "    UnrealSwitch(world, shape, its.enabled == 0, solid ? its.density : 0);",
        "    world.Edit<Box3D.CollisionFilter>(shape, now) { now.mask = mask; }",
        "T    if (world.Has<UnrealSees>(shape)) world.Edit<UnrealSees>(shape, now) { now.kinds = sees & $O; }",
        "}",
        "",
        "void UnrealSetPiece(mut World world, Entity shape, long which, int enabled)",
        "{",
        "    if (!world.TryGet<UnrealPiece>(shape, out var was) || was.Which != which || was.enabled == enabled) return;",
        "    world.Edit<UnrealPiece>(shape, its) { its.enabled = enabled; }",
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
        "// The Parts of an Actor that just spawned are there after its first lines ran, which may have turned one off",
        "event(EarlySpawned) UnrealFitPart(UnrealPiece its, Box3D.Part part, mut World world)",
        "{",
        "    for (var e = world.FirstChild(part.of); e != default; e = world.NextSibling(e))",
        "        if (world.TryGet<UPrimitiveComponent>(e, out var now) && now.Which == its.Which) UnrealSetPiece(world, this, its.Which, now.Enabled);",
        "}",
        "",
    };
    if (!l->collider->used) return;
    put_filter_lines(l, glue, sizeof glue / sizeof *glue, touches);
}
