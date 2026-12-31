// The match's collision, asked by simulated code as it is and as a player saw it: Match::LineTrace, SphereTrace, BoxTrace and CapsuleTrace, their Multi
// and ForObjects forms, and the overlaps. Unreal's own names, over Box3D's queries, and Match::Rewind.
// Included by lower.c, above match_call.
//
// A shape's mask says which channels it blocks in its low half, in its high one which it only overlaps, which a Multi
// trace asks for too, and whether it's asked for at all (UnrealAsked): a sensor beside a shape isn't (PurrBodies.cpp).
// A channel that is a kind of object is in the low half for what stops such a body, too. So a shape that stops one and isn't
// asked for (Physics Only) lacks UnrealAsked, and one that is asked for and stops none (Query Only) has bit 30 there, and the
// kinds it blocks beside it: what a trace on such a channel meets is asked whether it answers (UnrealAnswersTo).

enum { T_LINE, T_SPHERE, T_BOX, T_CAPSULE, T_SHAPES };

// Shapes traced, a bit each for: one, Multi, and Multi of objects
enum { T_ONE = 1, T_MULTI = 1 << 4, T_ALL = 1 << 8 };

static const char *const trace_shapes[] = {"Line", "Sphere", "Box", "Capsule"};

// "BoxTraceMultiForObjects": its shape, whether each and of which objects. -1 for no trace
static int trace_of(const str n, bool *multi, bool *objects)
{
    static const char *const ends[] = {"", "Multi", "ForObjects", "MultiForObjects"};
    for (int i = 0; i < T_SHAPES; i++)
        for (int k = 0; k < 4; k++)
            if (str_eq_c(n, text("%sTrace%s", trace_shapes[i], ends[k]))) {
                *multi = k & 1;
                *objects = k & 2;
                return i;
            }
    return -1;
}

// ECC_Pawn, FCollisionObjectQueryParams::AllDynamicObjects, or ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_Vehicle):
// the kinds of object as bits, 0 for what says none
static long long objects_of(const lowering *l, const expr *e)
{
    const int bit = channel_of(e);
    if (bit >= 0) return 1LL << bit;
    if (e->kind == E_PAREN) return objects_of(l, e->a);
    if (e->kind == E_BINARY && op(e, "|")) {
        const long long a = objects_of(l, e->a), b = objects_of(l, e->b);
        return a && b ? a | b : 0;
    }
    if (e->kind == E_SCOPE && str_eq_c(e->scope, "FCollisionObjectQueryParams"))
        return str_eq_c(e->name, "AllObjects") ? l->objects : str_eq_c(e->name, "AllStaticObjects") ? 1 : str_eq_c(e->name, "AllDynamicObjects") ? l->objects & ~1LL : 0;
    const bool made = (e->kind == E_MAKE && e->type && str_eq_c(e->type->name, "FCollisionObjectQueryParams"))
        || (e->kind == E_CALL && e->a && e->a->kind == E_NAME && (str_eq_c(e->a->name, "FCollisionObjectQueryParams") || str_eq_c(e->a->name, "ECC_TO_BITFIELD")));
    return made && e->args.count == 1 ? objects_of(l, e->args.items[0]) : 0;
}

// The shape's own arguments, from the `at`th: "Box3D.Sphere { ... }, turned". NULL for one that's wrong, said
static const char *shape_of(lowering *l, const expr *call, const int shape, const int at)
{
    if (shape == T_SPHERE) return text("Box3D.Sphere { radius = %s }, quaternion.identity, ", arg(l, call, at, &t_float));
    if (shape == T_BOX) {
        const value half = {.s = arg(l, call, at, &t_vec3), .compound = call->args.items[at]->kind != E_NAME && call->args.items[at]->kind != E_MAKE};
        const char *turn = arg(l, call, at + 1, &t_quat);
        return text("Box3D.Box { size = %s * 2.0 }, %s, ", wrap(half), turn);
    }
    if (shape == T_CAPSULE) {
        const value half = {.s = arg(l, call, at + 1, &t_float), .compound = call->args.items[at + 1]->kind != E_NAME && call->args.items[at + 1]->kind != E_NUMBER};
        return text("Box3D.Capsule { radius = %s, height = %s * 2.0 }, UnrealUpright, ", arg(l, call, at, &t_float), wrap(half));
    }
    return "";
}

// Match::LineTrace(Hit, Start, End, Ignore, Channel), with a shape's own values after End, and Objects before Ignore, which is
// an Actor or a list of them.
// `past`: the FMatchRewind asked, NULL for the match as it is
static value trace_call(lowering *l, const expr *call, const str n, const char *past)
{
    static const char *const shaped[] = {"", ", Radius", ", HalfSize, Orientation", ", Radius, HalfHeight"};
    static const int own[] = {0, 1, 2, 2};
    bool multi = false, objects = false;
    const int shape = trace_of(n, &multi, &objects), more = own[shape];
    const char *usage = text(STR_FMT "(%s, Start, End%s%s, this)", STR_ARG(n), multi ? "Hits" : "Hit", shaped[shape], objects ? ", ECC_Pawn" : "");
    if (!takes(l, call, 3 + more + objects, 5 + more)) {
        NOTE(l, "write %s%s", past ? "Past." : "Match::", usage);
        return lost(l);
    }
    const expr *into = call->args.items[0];
    const value hit = lower_expr(l, into);
    const type *one = multi ? hit.type->kind == K_LIST ? hit.type->item : NULL : hit.type;
    if (!one || one->kind != K_STRUCT || !str_eq_c(one->of->name, "FHitResult") || !hit.local) {
        if (hit.type->kind == K_BAD) return lost(l);
        SAY(l, into->at, "PUE0005: what a trace meets goes in a local: %s; if (%s%s) ...", multi ? "TArray<FHitResult> Hits" : "FHitResult Hit", past ? "Past." : "Match::", usage);
        return lost(l);
    }
    if (!can_change(l, into, hit)) return lost(l);
    changes(l, hit.local->slot);
    long long which = 1LL << 3; // ECC_Visibility
    const int at = 3 + more;
    if (objects) {
        which = objects_of(l, call->args.items[at]);
        if (!which) {
            SAY(l, call->args.items[at]->at, "PUE0005: write which kinds of object here: ECC_Pawn, FCollisionObjectQueryParams::AllDynamicObjects, "
                                             "or ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_Vehicle)");
            return lost(l);
        }
    } else if (call->args.count == 5 + more) {
        const int bit = channel_of(call->args.items[4 + more]);
        if (bit < 0) {
            SAY(l, call->args.items[4 + more]->at, "PUE0005: write the channel here, like ECC_Visibility or ECC_GameTraceChannel1, up to ECC_GameTraceChannel16");
            return lost(l);
        }
        which = 1LL << bit;
    }
    l->physics = true;
    l->asks_objects |= objects;
    if (!past) reach(l, N_PHYSICS);
    const char *of = past ? past : "purrPhysics";
    use(l, one->of);
    const char *from = arg(l, call, 1, &t_vec3), *to = arg(l, call, 2, &t_vec3), *is = shape_of(l, call, shape, 3);
    bool several;
    const char *ignore = passed_by(l, call, at + objects, usage, &several);
    if (!ignore) return lost(l);
    unsigned *asked = &l->traces[past != NULL], *by = &l->traces_by[past != NULL];
    *(several ? by : asked) |= T_ONE << T_LINE | (unsigned)T_ONE << shape;
    if (multi) *(several ? by : asked) |= (unsigned)(objects ? T_ALL : T_MULTI) << shape;
    // A trigger blocks no kind of object, so one that a kind of object's channel would meet only overlaps it
    const bool kind = !objects && which & l->objects;
    l->asks_kinds |= kind;
    const char *sensors = objects || !(which & l->objects) ? "true" : "false";
    const char *filter = objects ? text("Box3D.QueryFilter { category = UnrealAsked, mask = %lld }", which) : text("Box3D.QueryFilter { category = %lld }", kind ? which | 1LL << 30 : which);
    const char *some = several ? "Past" : "";
    if (!multi) return made(text("UnrealTrace%s(%s, %s, %s%s, %s, %s, %s, %s, out %s)", some, of, world(l, false), is, from, to, ignore, filter, sensors, hit.s), &t_bool);
    if (objects) return made(text("UnrealTraceAll%s(%s, %s, %s%s, %s, %s, %lld, out %s)", some, of, world(l, false), is, from, to, ignore, which, hit.s), &t_bool);
    return made(text("UnrealTraceMulti%s(%s, %s, %s%s, %s, %s, %s, %s, Box3D.QueryFilter { category = %lld }, out %s)", some, of, world(l, false), is, from, to, ignore, filter, sensors,
        (long long)((unsigned long long)which << 32), hit.s), &t_bool);
}

// 1 for ActorSweep, 2 for ActorSweepMulti, 0 for neither
static int sweep_of(const str n)
{
    return str_eq_c(n, "ActorSweep") ? 1 : str_eq_c(n, "ActorSweepMulti") ? 2 : 0;
}

// Match::ActorSweep(Hit, Actor, Start, End): what an Actor's own collision would stop at, moved from one place to another.
// No channel is asked: each of its shapes meets what it collides with, as the physics has them
static value sweep_call(lowering *l, const expr *call, const str n)
{
    const bool multi = sweep_of(n) == 2;
    const char *usage = text(STR_FMT "(%s, this, Start, End)", STR_ARG(n), multi ? "Hits" : "Hit");
    if (!takes(l, call, 4, 4)) {
        NOTE(l, "write Match::%s", usage);
        return lost(l);
    }
    const expr *into = call->args.items[0];
    const value hit = lower_expr(l, into);
    const type *one = multi ? hit.type->kind == K_LIST ? hit.type->item : NULL : hit.type;
    if (!one || one->kind != K_STRUCT || !str_eq_c(one->of->name, "FHitResult") || !hit.local) {
        if (hit.type->kind == K_BAD) return lost(l);
        SAY(l, into->at, "PUE0005: what a sweep meets goes in a local: %s; if (Match::%s) ...", multi ? "TArray<FHitResult> Hits" : "FHitResult Hit", usage);
        return lost(l);
    }
    if (!can_change(l, into, hit)) return lost(l);
    changes(l, hit.local->slot);
    l->physics = true;
    reach(l, N_PHYSICS);
    use(l, one->of);
    const char *who = passed_by(l, call, 1, usage, NULL);
    if (!who) return lost(l);
    const char *from = arg(l, call, 2, &t_vec3), *to = arg(l, call, 3, &t_vec3);
    l->sweeps |= multi ? 2 : 1;
    return made(text("UnrealSweep%s(purrPhysics, %s, %s, %s, %s, out %s)", multi ? "All" : "", world(l, false), who, from, to, hit.s), &t_bool);
}

static int overlap_of(const str n)
{
    return str_eq_c(n, "SphereOverlapActors") ? T_SPHERE : str_eq_c(n, "BoxOverlapActors") ? T_BOX : str_eq_c(n, "CapsuleOverlapActors") ? T_CAPSULE : -1;
}

// Match::SphereOverlapActors(Found, Location, Radius, Ignore), BoxOverlapActors with half the box's size for a Radius,
// and CapsuleOverlapActors with a HalfHeight after it
static value overlap_call(lowering *l, const expr *call, const str n, const char *past)
{
    static const char *const shaped[] = {"", "Radius", "Extent", "Radius, HalfHeight"};
    const int shape = overlap_of(n), more = shape == T_CAPSULE;
    const char *usage = text(STR_FMT "(Found, Location, %s, this)", STR_ARG(n), shaped[shape]);
    if (!takes(l, call, 3 + more, 4 + more)) return lost(l);
    const value found = lower_expr(l, call->args.items[0]);
    if (found.type->kind != K_LIST || found.type->item->kind != K_OBJECT || !found.type->item->of->simulated || found.type->item->of->component) {
        if (found.type->kind != K_BAD) {
            SAY(l, call->args.items[0]->at, "PUE0005: what's found goes in a TArray of a simulated Actor's class, which says which are looked for");
            NOTE(l, "TArray<AHero*> Found; if (%s%s) ...", past ? "Past." : "Match::", usage);
        }
        return lost(l);
    }
    if (!can_change(l, call->args.items[0], found)) return lost(l);
    l->physics = true;
    l->overlaps[past != NULL] |= 1U << shape;
    if (!past) reach(l, N_PHYSICS);
    const char *at = arg(l, call, 1, &t_vec3), *is;
    if (shape == T_BOX) {
        const expr_kind kind = call->args.items[2]->kind;
        is = text("Box3D.Box { size = %s * 2.0 }, ", wrap((value){.s = arg(l, call, 2, &t_vec3), .compound = kind != E_NAME && kind != E_MAKE}));
    } else {
        is = shape_of(l, call, shape, 2);
        if (shape == T_SPHERE) is = text("%.*s", (int)(strlen(is) - strlen("quaternion.identity, ")), is); // One way round is all there is
    }
    bool several;
    const char *ignore = passed_by(l, call, 3 + more, usage, &several);
    if (!ignore) return lost(l);
    const type passed = {.kind = K_LIST, .item = pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))), .name = {"TArray", 6}};
    ignore = asked_again(l, ignore, several ? &passed : passed.item, call->at);
    const char *its = text("purrFound%d", ++l->made), *one = text("purrOne%d", l->made);
    use(l, found.type->item->of);
    put(l, call->at, "mut List<Entity> %s = [];", its);
    put(l, call->at, "foreach (var %s in UnrealOverlap(%s, %s%s))", one, past ? past : "purrPhysics", is, at);
    put(l, (loc){0}, "{");
    l->depth++;
    put(l, call->at, "if (%s && %s.Has<%s>(%s)) %s.Add(%s);", several ? text("!%s.Contains(%s)", ignore, one) : text("%s != %s", one, ignore), world(l, false), part_name(found.type->item->of), one, its, one);
    l->depth--;
    put(l, (loc){0}, "}");
    put_change(l, call->at, found, "", text(" = %s", its));
    if (l->line == call) return made("", &t_void);
    return (value){.s = text("%s.count > 0", its), .type = &t_bool, .compound = true};
}

static bool has_past(lowering *l, const loc at, const char *what)
{
    if (l->keeps_past) return true;
    SAY(l, at, "PUE0016: %s: Max Rewind is 0", what);
    NOTE(l, "set Project Settings > Plugins > PurrNet Cheetah > Max Rewind to the seconds a shot may look back, like 0.5, and tick Rewind on the Purr Body of what can be shot");
    return false;
}

// Match::Rewind(Past): the match's collision as the player whose Actor this is saw it, false where that's gone by
static value rewind_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 1)) {
        NOTE(l, "write FMatchRewind Past; if (Match::Rewind(Past) && Past.LineTrace(Hit, Start, End, this)) ...");
        return lost(l);
    }
    const expr *into = call->args.items[0];
    const value past = lower_expr(l, into);
    if (!same(past.type, &t_rewind) || !past.local) {
        if (past.type->kind == K_BAD) return lost(l);
        SAY(l, into->at, "PUE0005: the past goes in a local: FMatchRewind Past; if (Match::Rewind(Past)) ...");
        return lost(l);
    }
    if (!can_change(l, into, past)) return lost(l);
    if (!has_past(l, call->at, "Match::Rewind has no past to look at")) return lost(l);
    if (!of_this_tick(l, call->at, "what the player saw, which Match::Rewind asks for,")) return lost(l);
    changes(l, past.local->slot);
    l->physics = l->asks_past = true;
    reach(l, N_PHYSICS);
    reach(l, N_ACTIONS);
    screens(l, SCREEN_PAST);
    return made(text("purrPhysics.Rewind(purrInput.viewTime, out %s)", past.s), &t_bool);
}

// Past.LineTrace(Hit, Start, End, this), and the rest that Match has
static value past_call(lowering *l, const expr *call, const value on, const str n)
{
    bool multi, objects;
    if (trace_of(n, &multi, &objects) >= 0) return trace_call(l, call, n, wrap(on));
    if (overlap_of(n) >= 0) return overlap_call(l, call, n, wrap(on));
    SAY(l, call->at, "PUE0007: FMatchRewind has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has Match's traces and overlaps: LineTrace, SphereTrace, BoxTrace and CapsuleTrace, each with Multi, ForObjects or both after it, SphereOverlapActors, BoxOverlapActors "
            "and CapsuleOverlapActors");
    return lost(l);
}

// The lines of `code`, with $S its shape's parameters, $s them handed on, $0 whether it has no size, $P what's asked,
// the past or the match as it is, and $I who it passes by: an Actor, or several. `K` first is a line for the channels that
// are kinds of object
static void put_shaped(lowering *l, const char *const *code, const int shape, const bool past, const bool several)
{
    static const char *const params[] = {"", "Box3D.Sphere shape, quaternion turn, ", "Box3D.Box shape, quaternion turn, ", "Box3D.Capsule shape, quaternion turn, "};
    static const char *const none[] = {"", "shape.radius <= 0", "shape.size.x <= 0 && shape.size.y <= 0 && shape.size.z <= 0", "shape.radius <= 0"};
    for (; *code; code++) {
        const char *line = *code;
        if (*line == 'K' && !l->asks_kinds) continue;
        if (*line == 'K') line++;
        if (*line == '-' && shape != T_LINE) continue;  // The line's alone
        if (*line == '+' && shape == T_LINE) continue; // ...and a shape's
        if (*line == '-' || *line == '+') line++;
        sb out = {0};
        for (const char *c = line; *c; c++) {
            if (*c != '$') sb_putn(&out, c, 1);
            else if (*++c == 'S') sb_put(&out, params[shape]);
            else if (*c == 's') sb_put(&out, shape == T_LINE ? "" : "shape, turn, ");
            else if (*c == 'P') sb_put(&out, past ? "Box3D.Query" : "Box3D.Physics");
            else if (*c == 'I') sb_put(&out, several ? "List<Entity> ignore" : "Entity ignore");
            else sb_put(&out, none[shape]);
        }
        put(l, (loc){0}, "%s", out.data ? out.data : "");
    }
}

static void put_traces(lowering *l)
{
    static const char *const both[] = {
        "FHitResult UnrealMet(World world, float3 start, float3 end, Box3D.RayHit met, bool blocks)",
        "{",
        "    return FHitResult { bBlockingHit = blocks, Time = met.fraction, Distance = Math.Distance(start, end) * met.fraction, Location = start + (end - start) * met.fraction,",
        "        ImpactPoint = met.point, ImpactNormal = met.normal, HitActor = world.Has<ASimulatedActor>(met.entity) ? met.entity : default$B };",
        "}",
        "",
        "Box3D.Body UnrealPassed(World world, Entity ignore)",
        "{",
        "    if (world.TryGet<Box3D.Body>(ignore, out var body)) return body;",
        "    return Box3D.Body { };",
        "}",
        "",
        NULL,
    };
    static const char *const swept[] = {
        "// Where an Actor's own collision, turned as it is, would stop on the way. What it starts in is passed by",
        "bool UnrealSweep(Box3D.Physics physics, World world, Entity who, float3 start, float3 end, out FHitResult hit)",
        "{",
        "    hit = FHitResult { Time = 1.0, Location = end, ImpactPoint = end };",
        "    mut var body = UnrealPassed(world, who);",
        "    body.position = start;",
        "    if (!physics.Cast(body, end - start, out var met, false, false)) return false;",
        "    hit = UnrealMet(world, start, end, met, true);",
        "    return true;",
        "}",
        "",
    };
    static const char *const swept_all[] = {
        "// Everything that would stop an Actor's own collision on the way, nearest first",
        "bool UnrealSweepAll(Box3D.Physics physics, World world, Entity who, float3 start, float3 end, out List<FHitResult> hits)",
        "{",
        "    hits = [];",
        "    mut var body = UnrealPassed(world, who);",
        "    body.position = start;",
        "    physics.CastAll(body, end - start, out var all, false, false);",
        "    foreach (var met in all) hits.Add(UnrealMet(world, start, end, met, true));",
        "    return hits.count > 0;",
        "}",
        "",
    };
    static const char *const one[] = {
        "// The first that blocks it. What it starts inside is passed by",
        "bool UnrealTrace($P physics, World world, $Sfloat3 start, float3 end, $I, Box3D.QueryFilter filter, bool sensors, out FHitResult hit)",
        "{",
        "+    if ($0) return UnrealTrace(physics, world, start, end, ignore, filter, sensors, out hit);",
        "    hit = FHitResult { Time = 1.0, Location = end, ImpactPoint = end };",
        "-    if (!physics.Raycast(start, end, out var met, UnrealPassed(world, ignore), sensors, filter)) return false;",
        "+    if (!physics.Cast(shape, start, turn, end, out var met, UnrealPassed(world, ignore), sensors, false, filter)) return false;",
        "K    if (!sensors && !UnrealAnswersTo(world, met.part, filter.category)) // The next that does",
        "K    {",
        "K-        physics.RaycastAll(start, end, out var all, UnrealPassed(world, ignore), sensors, filter);",
        "K+        physics.CastAll(shape, start, turn, end, out var all, UnrealPassed(world, ignore), sensors, filter);",
        "K        foreach (var next in all)",
        "K        {",
        "K+            if (next.fraction == 0) continue; // What it starts inside",
        "K            if (!UnrealAnswersTo(world, next.part, filter.category)) continue;",
        "K            hit = UnrealMet(world, start, end, next, true);",
        "K            return true;",
        "K        }",
        "K        return false;",
        "K    }",
        "    hit = UnrealMet(world, start, end, met, true);",
        "    return true;",
        "}",
        "",
        NULL,
    };
    static const char *const multi[] = {
        "// Each that overlaps the channel on the way to the first that blocks it, and that one last",
        "bool UnrealTraceMulti($P physics, World world, $Sfloat3 start, float3 end, $I, Box3D.QueryFilter blocks, bool sensors, Box3D.QueryFilter overlaps,",
        "    out List<FHitResult> hits)",
        "{",
        "    hits = [];",
        "    var blocked = UnrealTrace(physics, world, $sstart, end, ignore, blocks, sensors, out var last);",
        "-    physics.RaycastAll(start, end, out var all, UnrealPassed(world, ignore), true, overlaps);",
        "+    physics.CastAll(shape, start, turn, end, out var all, UnrealPassed(world, ignore), true, overlaps);",
        "    foreach (var met in all)",
        "    {",
        "        if (met.fraction <= last.Time) hits.Add(UnrealMet(world, start, end, met, false));",
        "    }",
        "    if (blocked) hits.Add(last);",
        "    return blocked;",
        "}",
        "",
        NULL,
    };
    static const char *const every[] = {
        "// Each of those kinds of object on the way, nearest first, whatever it answers to a channel",
        "bool UnrealTraceAll($P physics, World world, $Sfloat3 start, float3 end, $I, long objects, out List<FHitResult> hits)",
        "{",
        "    hits = [];",
        "-    physics.RaycastAll(start, end, out var all, UnrealPassed(world, ignore), true, Box3D.QueryFilter { category = UnrealAsked, mask = objects });",
        "+    physics.CastAll(shape, start, turn, end, out var all, UnrealPassed(world, ignore), true, Box3D.QueryFilter { category = UnrealAsked, mask = objects });",
        "    foreach (var met in all) hits.Add(UnrealMet(world, start, end, met, true));",
        "    return hits.count > 0;",
        "}",
        "",
        NULL,
    };
    // ...and passing by several: what's met is asked of each, nearest first
    static const char *const one_by[] = {
        "bool UnrealTracePast($P physics, World world, $Sfloat3 start, float3 end, $I, Box3D.QueryFilter filter, bool sensors, out FHitResult hit)",
        "{",
        "+    if ($0) return UnrealTracePast(physics, world, start, end, ignore, filter, sensors, out hit);",
        "    hit = FHitResult { Time = 1.0, Location = end, ImpactPoint = end };",
        "-    physics.RaycastAll(start, end, out var all, sensors, filter);",
        "+    physics.CastAll(shape, start, turn, end, out var all, sensors, filter);",
        "    foreach (var met in all)",
        "    {",
        "+        if (met.fraction == 0) continue; // What it starts inside",
        "        if (ignore.Contains(met.entity)) continue;",
        "K        if (!sensors && !UnrealAnswersTo(world, met.part, filter.category)) continue;",
        "        hit = UnrealMet(world, start, end, met, true);",
        "        return true;",
        "    }",
        "    return false;",
        "}",
        "",
        NULL,
    };
    static const char *const multi_by[] = {
        "bool UnrealTraceMultiPast($P physics, World world, $Sfloat3 start, float3 end, $I, Box3D.QueryFilter blocks, bool sensors, Box3D.QueryFilter overlaps,",
        "    out List<FHitResult> hits)",
        "{",
        "    hits = [];",
        "    var blocked = UnrealTracePast(physics, world, $sstart, end, ignore, blocks, sensors, out var last);",
        "-    physics.RaycastAll(start, end, out var all, true, overlaps);",
        "+    physics.CastAll(shape, start, turn, end, out var all, true, overlaps);",
        "    foreach (var met in all)",
        "    {",
        "        if (met.fraction <= last.Time && !ignore.Contains(met.entity)) hits.Add(UnrealMet(world, start, end, met, false));",
        "    }",
        "    if (blocked) hits.Add(last);",
        "    return blocked;",
        "}",
        "",
        NULL,
    };
    static const char *const every_by[] = {
        "bool UnrealTraceAllPast($P physics, World world, $Sfloat3 start, float3 end, $I, long objects, out List<FHitResult> hits)",
        "{",
        "    hits = [];",
        "-    physics.RaycastAll(start, end, out var all, true, Box3D.QueryFilter { category = UnrealAsked, mask = objects });",
        "+    physics.CastAll(shape, start, turn, end, out var all, true, Box3D.QueryFilter { category = UnrealAsked, mask = objects });",
        "    foreach (var met in all)",
        "    {",
        "        if (!ignore.Contains(met.entity)) hits.Add(UnrealMet(world, start, end, met, true));",
        "    }",
        "    return hits.count > 0;",
        "}",
        "",
        NULL,
    };
    const unsigned traces = l->traces[0] | l->traces[1] | l->traces_by[0] | l->traces_by[1], overlaps = l->overlaps[0] | l->overlaps[1];
    if (overlaps || traces & 0xFFU * T_ALL || l->asks_objects) put(l, (loc){0}, "const long UnrealAsked = 0x4000000000000000; // In the mask of every shape a query may meet");
    if ((traces | overlaps) & (T_ONE | T_MULTI | T_ALL) << T_CAPSULE)
        put(l, (loc){0}, "const quaternion UnrealUpright = quaternion(0.70710678, 0, 0, 0.70710678); // Box3D's capsule lies along its y, and Unreal's stands along z");
    for (const char *const *line = both; (traces || l->sweeps) && *line; line++) {
        const char *const bone = strstr(*line, "$B");
        if (bone) put(l, (loc){0}, "%.*s%s%s", (int)(bone - *line), *line, l->animator && l->physics ? ", BoneName = UnrealBoneMet(world, met.part)" : "", bone + 2);
        else put(l, (loc){0}, "%s", *line);
    }
    static const char *const answers[] = {
        "// Whether a shape blocks the channel of a kind of object, `asked`: what stops such a body does, where queries may ask of it",
        "bool UnrealAnswersTo(World world, Entity shape, long asked)",
        "{",
        "    long channel = asked & 0x3FFFFFFFL;",
        "    if (!world.TryGet<Box3D.CollisionFilter>(shape, out var its)) return true;",
        "    if ((its.mask & channel) != 0) return (its.mask & 0x4000000000000000) != 0;",
        "C    if (world.TryGet<UnrealPiece>(shape, out var piece)) return (piece.mask & channel) != 0;",
        "    return world.TryGet<UnrealAsks>(shape, out var asks) && (asks.kinds & channel) != 0;",
        "}",
        "",
    };
    static const char *const asks[] = {PUT_ASKS ""};
    if (l->asks_kinds && !l->uses_answer && !l->uses_become && !l->collider->used) PUT_LINES(l, asks);
    if (l->asks_kinds) put_filter_lines(l, answers, sizeof answers / sizeof *answers, false);
    if (l->sweeps & 1) PUT_LINES(l, swept);
    if (l->sweeps & 2) PUT_LINES(l, swept_all);
    for (int k = 0; k < 2 * T_SHAPES; k++) {
        const int i = k % T_SHAPES;
        const bool past = k >= T_SHAPES;
        for (int by = 0; by < 2; by++) {
            const unsigned asked = by ? l->traces_by[past] : l->traces[past];
            if (asked & (unsigned)T_ONE << i) put_shaped(l, by ? one_by : one, i, past, by);
            if (asked & (unsigned)T_MULTI << i) put_shaped(l, by ? multi_by : multi, i, past, by);
            if (asked & (unsigned)T_ALL << i) put_shaped(l, by ? every_by : every, i, past, by);
        }
    }
    for (int k = 0; k < 2 * T_SHAPES; k++) {
        const int i = k % T_SHAPES;
        const bool past = k >= T_SHAPES;
        if (!(l->overlaps[past] & 1U << i)) continue;
        put(l, (loc){0}, "// Whose collision a shape meets, one that only overlaps too, each once and in an order every machine has");
        put(l, (loc){0}, "List<Entity> UnrealOverlap(Box3D.%s physics, Box3D.%s shape, %sfloat3 at)", past ? "Query" : "Physics", trace_shapes[i], i == T_CAPSULE ? "quaternion turn, " : "");
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    physics.Overlap(shape, at, %s, out var met, true, Box3D.QueryFilter { category = UnrealAsked });", i == T_CAPSULE ? "turn" : "quaternion.identity");
        put(l, (loc){0}, "    return met;");
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
}
