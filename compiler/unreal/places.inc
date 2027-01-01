// Where an Actor is and what it's attached to, by Unreal's own names: its Transform and its
// links in the World. Included by lower.c ahead of body_call.
//
// lowering.attaches: an Actor is attached to another somewhere, in the code or in a level. Only then do its scale in the
// level, its body's place and its Destroy count what it's attached to in, so any other match is as if there were none.
//
// lowering.level_parents: a level has an Actor attached to one that isn't in the match, a mesh dragged in or an empty one, and
// code asks for its place on that. The match has the Actor where it is in the level, and beside it where that other one stands
// (PlainParents.Parent, which PurrBuild.cpp writes): a place on it is worked out from the two (packages/plainparents). Nothing
// else of the match knows of it, so an Actor's place in the level, its body and what's seen of it are as in a match whose code
// doesn't ask.

static bool can_change(lowering *l, const expr *e, value v);
static void put_change(lowering *l, loc at, value to, const char *before, const char *after);
static const type *pointer_to(decl *of);

static void attaches(lowering *l)
{
    l->grew |= !l->attaches;
    l->attaches = l->uses_rotation = true;
}

// Code gives an Actor of the match another scale, which its shapes go by (put_wheels_rescale)
static void resizes(lowering *l)
{
    l->grew |= !l->resizes;
    l->resizes = true;
}

// `line`, where `$P` is a Transform's place in the level, `$A` the entity `e`'s, whose Transform `at` is as its method has left it
// so far, and `$W` a World for what asks what's above it (`$V` for a function it's handed to, which takes it as `$X`), and `$T` the Time for what asks when that last changed (UnrealRelink). In a match with nothing attached that's its own place, with nothing to ask
static const char *placed(const lowering *l, const char *line)
{
    static const char *const words[][3] = {{"$P", "localPosition", "position"}, {"$A", "at.localPosition", "Math.Transform(world.ParentToWorld(e), at.localPosition)"},
        {"$W", "", ", World world"}, {"$V", "", ", world, this"}, {"$X", "", ", World world, Entity me"}};
    if (!strchr(line, '$')) return line;
    sb out = {0};
    while (*line) {
        const char *word = NULL;
        for (size_t i = 0; !word && i < sizeof words / sizeof *words; i++)
            if (!strncmp(line, words[i][0], 2)) word = words[i][1 + l->attaches];
        if (!word && !strncmp(line, "$T", 2)) word = l->relinks ? ", Time time" : "";
        if (word) sb_put(&out, word);
        else sb_putn(&out, line, 1);
        line += word ? 2 : 1;
    }
    return out.data;
}

// The turn it has in the level. `e`: another Actor, NULL for this one
static char *turn_of(lowering *l, const char *e)
{
    l->uses_rotation = true;
    const char *const who = e ? e : me(l);
    return text("UnrealTurned(%s.ParentTurn(%s), %s.ParentFlips(%s), %s.localRotation)", world(l, false), who, world(l, false), who,
                e ? text("%s.Get<Transform>(%s)", world(l, false), e) : place(l, false));
}

// ...as one of its own, which counts from what it's attached to
static char *turn_to(lowering *l, const char *e, const char *turn)
{
    l->uses_rotation = true;
    const char *const who = e ? e : me(l);
    return text("UnrealTurnedUnder(%s.ParentTurn(%s), %s.ParentFlips(%s), %s)", world(l, false), who, world(l, false), who, turn);
}

static const char *location_of(lowering *l, const char *e)
{
    if (!e && !l->runs_own && !l->attaches) return text("%s.localPosition", place(l, false)); // A function's: with nothing attached there's nothing to ask
    if (e && !loop_at(l, e)) return text("%s.LocalToWorld(%s).c3.xyz", world(l, false), e);
    return text("%s.position", e ? other(l, NULL, e) : place(l, false)); // The same bits
}

static const char *scale_of(lowering *l, const char *e)
{
    const char *own = text("%s.localScale", e ? other(l, NULL, e) : place(l, false));
    return l->attaches ? text("%s * UnrealScaleAbove(%s, %s)", own, world(l, false), e ? e : me(l)) : own;
}

static const char *scale_to(lowering *l, const char *e, const char *scale)
{
    return l->attaches ? text("UnrealOver(%s, UnrealScaleAbove(%s, %s))", scale, world(l, false), e ? e : me(l)) : scale;
}

// `what`, inside an Edit of the component `of` of the entity `e` as `as`. What it reads of the same one is read there, as
// Other->Hp = Other->Hp - 1 does: a Get beside an Edit of it is an error in Purr
static char *edited(lowering *l, const char *of, const char *e, const char *as, const char *what)
{
    const char *const get = text("%s.Get<%s>(%s)", world(l, true), of, e);
    sb out = {0};
    for (const char *hit; (hit = strstr(what, get)); what = hit + strlen(get)) sb_printf(&out, "%.*s%s", (int)(hit - what), what, as);
    sb_put(&out, what);
    return out.data;
}

static void put_edit(lowering *l, const loc at, const char *of, const char *e, const char *what)
{
    put(l, at, "%s.Edit<%s>(%s, purrOther) { %s }", world(l, true), of, e, edited(l, of, e, "purrOther", what));
}

// `to`, a `type` by a name where it asks what an Edit of another's Transform changes, which can't be asked inside it. What
// reads the Edit's own is worked out there
static const char *ahead(lowering *l, const loc at, const char *e, const char *type, const char *to)
{
    if (!e || strstr(to, "purrOther.") || (!strstr(to, "ToWorld(") && !strstr(to, ".ParentTurn(") && !strstr(to, "UnrealScale") && !strstr(to, "PlainParents."))) return to;
    const char *name = text("purrTo%d", ++l->made);
    put(l, at, "%s %s = %s;", type, name, to);
    return name;
}

// Its Transform's `field` is `to`, a `type`
static void put_place(lowering *l, const loc at, const char *e, const char *type, const char *field, const char *to)
{
    if (e) put_edit(l, at, "Transform", e, text("purrOther.%s = %s;", field, ahead(l, at, e, type, to)));
    else put(l, at, "%s.%s = %s;", place(l, true), field, to);
}

// It's seen where it is and not on the way there, and its body is there without pushing what's between: Unreal's
// TeleportPhysics. It keeps its speed. `links`: what it's attached to changes at the tick's end, to `to`, or to nothing
// where that's NULL, and then its body goes there over the step, as Unreal's DetachFromActor has it
static void put_jump(lowering *l, const loc at, const char *e, const bool links, const char *to)
{
    const char *who = e ? e : me(l);
    put(l, at, "%s.Snap();", who);
    if (!l->physics) return;
    const char *there = location_of(l, e), *turn = turn_of(l, e);
    if (links) {
        const char *its = e ? text("%s.Get<Transform>(%s)", world(l, false), e) : place(l, false);
        there = text("%s.localPosition", its);
        turn = text("%s.localRotation", its);
        if (to) {
            const char *on = text("%s.LocalToWorld(%s)", world(l, false), to);
            l->uses_on = true;
            there = text("UnrealOn(%s, %s)", on, there);
            turn = text("Math.Normalize(UnrealTurned(%s, UnrealFlips(UnrealScaleIn(%s, %s)), %s))", turn_of(l, to), world(l, false), to, turn);
        }
        l->grew |= !l->relinks;
        l->relinks = true;
        reach(l, N_TIME);
        put(l, at, "UnrealRelink(%s, %s, purrTime);", world(l, true), who);
    }
    if (l->attaches) {
        const char *its = e ? text("%s.Get<Transform>(%s)", world(l, false), e) : place(l, false);
        l->carries = l->uses_rotation = true;
        const char *const own = text("UnrealFlips(%s.localScale)", its);
        put(l, at, "UnrealPutCarried(%s, %s, %s, %s, %s, %s);", world(l, true), who,
            !links ? text("%s.LocalToWorld(%s)", world(l, false), who)
                   : !to ? text("UnrealMatrixOf(%s)", its) : text("Math.Mul(%s.LocalToWorld(%s), UnrealMatrixOf(%s))", world(l, false), to, its),
            turn,
            !links ? text("%s.ParentFlips(%s) * %s", world(l, false), who, own)
                   : !to ? own : text("UnrealFlips(UnrealScaleIn(%s, %s)) * %s", world(l, false), to, own),
            links && !to ? "false" : "true");
    }
    if (links && !to) {
        put(l, at, "UnrealSendBody(%s, %s, %s, %s);", world(l, true), who, there, turn);
        return;
    }
    if (!e && has_body(l->m)) { // Its own row's, which this method has
        put(l, at, "%s.position = %s;", body(l, true), there);
        put(l, at, "%s.rotation = %s;", body(l, true), turn);
        return;
    }
    l->uses_jump = true;
    if (!e) reach(l, N_JUMP); // A line further on may ask for the body, and then the next pass is above
    put(l, at, "UnrealJumpBody(%s, %s, %s, %s);", e ? world(l, true) : "purrWorld", who, there, turn);
}

// ETeleportType::TeleportPhysics, the argument `i`: whether it's a jump. False after an error
static bool jumps(lowering *l, const expr *call, const int i, bool *jump)
{
    if (call->args.count <= i) return true;
    const expr *how = call->args.items[i];
    const bool named = how->kind == E_NAME || (how->kind == E_SCOPE && str_eq_c(how->scope, "ETeleportType"));
    *jump = named && str_eq_c(how->name, "TeleportPhysics");
    if (*jump || (named && str_eq_c(how->name, "None"))) return true;
    SAY(l, how->at, "PUE0005: write ETeleportType::TeleportPhysics here, for a move that isn't seen on its way, or ETeleportType::None");
    if (named && str_eq_c(how->name, "ResetPhysics")) NOTE(l, "to stop its body too, write Body->SetPhysicsLinearVelocity(FVector::ZeroVector) after it");
    return false;
}

static bool is_false(const expr *e)
{
    return e->kind == E_BOOL && str_eq_c(e->name, "false");
}

// The rest of what Unreal's calls that move an Actor take, from the argument `i`: bSweep, its FHitResult, and how. False
// after an error
static bool moved_how(lowering *l, const expr *call, const str n, const int i, bool *jump)
{
    if (!takes(l, call, i, i + 3)) return false;
    if (call->args.count > i && !is_false(call->args.items[i])) {
        SAY(l, call->args.items[i]->at, "PUE0005: " STR_FMT " doesn't sweep in the match, so it goes through what's in the way: write false here", STR_ARG(n));
        NOTE(l, "to stop at it, ask the match first: FHitResult Hit; if (!Match::LineTrace(Hit, GetActorLocation(), To, this)) ... A UPurrCharacterMovement slides along it, as Match::MoveCapsule does");
        return false;
    }
    if (call->args.count > i + 1 && call->args.items[i + 1]->kind != E_NULL) {
        SAY(l, call->args.items[i + 1]->at, "PUE0005: there's no hit without a sweep: write nullptr here");
        return false;
    }
    return jumps(l, call, i + 2, jump);
}

// ---------------------------------------------------------------------------
// Attachment

// `n`, which goes by the Actor's place in the level where `world`, and else by its place on what it's attached to, is asked
// after a line that changes the latter as the tick ends: it would go by what it was attached to before
static bool too_late(lowering *l, const loc at, const char *e, const str n, const bool world)
{
    if (l->linked.count == 0) return false; // Asks for the entity where it has to alone
    const char *who = e ? e : me(l);
    for (int i = l->linked.count - 1; i >= 0; i--) {
        const struct linked *one = &l->linked.items[i];
        if (strcmp(one->who, who) != 0) continue;
        if (one->world == world) return false;
        SAY(l, at, "PUE0010: what it's attached to changes as the tick ends, so after the line that changes it " STR_FMT " would go by what it was attached to before", STR_ARG(n));
        if (world) NOTE(l, "write this line before that one, which then takes KeepWorldTransform, or go by its place on the other: SetActorRelativeLocation(At)");
        else NOTE(l, "write FAttachmentTransformRules::KeepRelativeTransform or a SnapToTarget rule in that line, or go by its place in the level: SetActorLocation(At)");
        return true;
    }
    return false;
}

static void link_changes(lowering *l, const char *who, const bool world)
{
    vec_push(l->linked, ((struct linked){who, world}));
}

// Code asks for a place on what an Actor is attached to, which the level is to say for one on what isn't in the match
static void asks_on(lowering *l)
{
    l->grew |= !l->asks_on;
    l->asks_on = true;
}

// ...or moves one by such a place, which is another way there only where that is of another size
static void moves_along(lowering *l)
{
    l->grew |= !l->moves_on;
    l->moves_on = true;
}

static bool link_changed(lowering *l, const char *e)
{
    if (l->linked.count == 0) return false;
    const char *who = e ? e : me(l);
    for (int i = 0; i < l->linked.count; i++)
        if (strcmp(l->linked.items[i].who, who) == 0) return true;
    return false;
}

// Where what an Actor is attached to stands, for one that isn't in the match. NULL in a match whose levels have none, and
// after a line that attaches it to another or to nothing
static const char *level_parent(lowering *l, const char *e)
{
    return l->level_parents && !link_changed(l, e) ? text("PlainParents.Of(%s, %s)", world(l, false), e ? e : me(l)) : NULL;
}

// A place, a turn or a size that code gives it there, as its Transform has it: "PutAt", "UnrealPutTurn" or "UnrealPutSize"
static const char *put_on(lowering *l, const char *on, const char *e, const char *put, const char *to)
{
    return on ? text("PlainParents.%s(%s, %s, %s)", put, world(l, true), e ? e : me(l), to) : to;
}

// As it goes: what's on one that isn't in the match and is attached to it stands in the level from then on, as it does
static void put_let_stand(lowering *l, const loc at, const char *e)
{
    put(l, at, "PlainParents.LetStand(%s, %s, %s, %s, %s);", world(l, true), e ? e : me(l), location_of(l, e), turn_of(l, e), scale_of(l, e));
}

static void put_destroy(lowering *l, const loc at, const char *who)
{
    acts(l, "destroys an Actor");
    if (l->attaches) {
        if (l->level_parents) put_let_stand(l, at, strcmp(who, me(l)) == 0 ? NULL : who);
        put(l, at, "%s.DestroyAlone<ASimulatedActor>();", who); // As Unreal: what's attached to it stays where it is
    } else put(l, at, "%s.Destroy();", who);
}

enum { RULE_RELATIVE, RULE_WORLD, RULE_SNAP };

static bool all_of(const int rules[3], const int rule)
{
    return rules[0] == rule && rules[1] == rule && rules[2] == rule;
}

// FAttachmentTransformRules, or FDetachmentTransformRules to let go, into what's kept of its place, its turn and its
// scale. bWeldSimulatedBodies is of a body that simulates, which is attached to nothing here. False after an error
static bool rules_of(lowering *l, const expr *e, const bool lets_go, int rules[3])
{
    static const struct {
        const char *name;
        int rules[3];
    } known[] = {
        {"KeepRelativeTransform", {RULE_RELATIVE, RULE_RELATIVE, RULE_RELATIVE}}, {"KeepWorldTransform", {RULE_WORLD, RULE_WORLD, RULE_WORLD}},
        {"SnapToTargetNotIncludingScale", {RULE_SNAP, RULE_SNAP, RULE_WORLD}}, {"SnapToTargetIncludingScale", {RULE_SNAP, RULE_SNAP, RULE_SNAP}},
    };
    static const char *const one[] = {"KeepRelative", "KeepWorld", "SnapToTarget"};
    const char *const of = lets_go ? "FDetachmentTransformRules" : "FAttachmentTransformRules", *const each = lets_go ? "EDetachmentRule" : "EAttachmentRule";
    for (int i = 0; e->kind == E_SCOPE && str_eq_c(e->scope, of) && i < (lets_go ? 2 : 4); i++) {
        if (!str_eq_c(e->name, known[i].name)) continue;
        for (int k = 0; k < 3; k++) rules[k] = known[i].rules[k];
        return true;
    }
    const int said = e->kind == E_CALL && e->a->kind == E_NAME && str_eq_c(e->a->name, of) ? e->args.count - 1 : 0;
    int found = 0;
    for (int k = 0; (said == 1 || said == 3) && k < said; k++) {
        const expr *rule = e->args.items[k];
        for (int i = 0; i < (lets_go ? 2 : 3); i++) {
            if (rule->kind != E_SCOPE || !str_eq_c(rule->scope, each) || !str_eq_c(rule->name, one[i])) continue;
            rules[k] = i;
            found++;
        }
    }
    if (said == 1) rules[1] = rules[2] = rules[0];
    if (said && found == said) return true;
    SAY(l, e->at, "PUE0005: write what it keeps here: %s::KeepWorldTransform, or KeepRelativeTransform%s", of, lets_go ? "" : ", SnapToTargetNotIncludingScale or SnapToTargetIncludingScale");
    NOTE(l, "or a rule for its place, one for its turn and one for its scale: %s(%s::%s, %s::KeepWorld, %s::KeepWorld, false)", of, each, lets_go ? "KeepRelative" : "SnapToTarget", each, each);
    return false;
}

// Its own place, turn and scale, as `rules` leave them under `to`, or in the level where that's NULL
static void put_rules(lowering *l, const loc at, const char *e, const char *to, const int rules[3])
{
    const char *const size = to ? text("UnrealScaleIn(%s, %s)", world(l, false), to) : NULL, *const its = to && (rules[0] == RULE_WORLD || rules[1] == RULE_WORLD) ? turn_of(l, to) : NULL;
    const char *const on = level_parent(l, e), *const own = on ? text("%s", e ? other(l, NULL, e) : place(l, false)) : NULL;
    if (on && rules[0] == RULE_RELATIVE) put_place(l, at, e, "float3", "localPosition", text("PlainParents.AtOn(%s, %s.localPosition)", on, own));
    if (on && rules[1] == RULE_RELATIVE) put_place(l, at, e, "quaternion", "localRotation", text("PlainParents.UnrealTurnOn(%s, %s.localRotation)", on, own));
    if (on && rules[2] == RULE_RELATIVE) put_place(l, at, e, "float3", "localScale", text("PlainParents.UnrealSizeOn(%s, %s.localScale)", on, own));
    if (rules[0] == RULE_SNAP) put_place(l, at, e, "float3", "localPosition", "float3(0, 0, 0)");
    else if (rules[0] == RULE_WORLD) {
        l->uses_under |= to != NULL;
        put_place(l, at, e, "float3", "localPosition", to ? text("UnrealUnder(%s, %s, %s, %s)", location_of(l, to), its, size, location_of(l, e)) : location_of(l, e));
    }
    if (rules[1] == RULE_SNAP) put_place(l, at, e, "quaternion", "localRotation", "quaternion.identity");
    else if (rules[1] == RULE_WORLD) put_place(l, at, e, "quaternion", "localRotation", to ? text("UnrealTurnedUnder(%s, UnrealFlips(%s), %s)", its, size, turn_of(l, e)) : turn_of(l, e));
    if (rules[2] == RULE_SNAP) put_place(l, at, e, "float3", "localScale", "float3(1, 1, 1)");
    else if (rules[2] == RULE_WORLD) put_place(l, at, e, "float3", "localScale", to ? text("UnrealOver(%s, %s)", scale_of(l, e), size) : scale_of(l, e));
}

// An Actor by a name, where `v` is worked out each time it's written
static const char *by_name(lowering *l, const loc at, const value v)
{
    if (v.own) return me(l);
    if (v.simple) return v.s;
    const char *name = text("purrActor%d", ++l->made);
    put(l, at, "Entity %s = %s;", name, v.s);
    return name;
}

// AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform), at the tick's end, when the links change. Where
// that moves it, it's a jump, as it is in Unreal. `on`: the Actor attached, of the class `of`
static value attach_call(lowering *l, const expr *call, const value on, const decl *of)
{
    int rules[3] = {0};
    if (!takes(l, call, 2, 3)) return lost(l);
    const expr *target = call->args.items[0], *socket = call->args.count > 2 ? call->args.items[2] : NULL;
    if (socket && !(socket->kind == E_NAME && str_eq_c(socket->name, "NAME_None"))) {
        SAY(l, socket->at, "PUE0006: a socket goes by the animation this machine shows, and the match has none: leave it out, and say where it is on the Actor with SetActorRelativeLocation");
        NOTE(l, "to show it in a hand, attach its mesh there in Tick, on this machine alone: Mesh->AttachToComponent(Hero->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT(\"hand_r\"))");
        return lost(l);
    }
    const value to = target->kind == E_THIS ? (value){.s = "", .type = pointer_to(l->m->owner), .own = true} : lower_expr(l, target);
    if (to.type->kind == K_BAD) return lost(l);
    if (to.type->kind != K_OBJECT || is_apart(to.type) || to.type->of->component) {
        SAY(l, target->at, "PUE0005: what it's attached to is an Actor of the match: AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform)");
        if (to.type->kind == K_NULL) NOTE(l, "to take it off what it's on, write DetachFromActor(FDetachmentTransformRules::KeepWorldTransform)");
        else if (to.type->kind == K_OBJECT) NOTE(l, "write GetOwner(), the Actor it's on");
        return lost(l);
    }
    if (!rules_of(l, call->args.items[1], false, rules)) return lost(l);
    attaches(l);
    if (rules[2] != RULE_WORLD) resizes(l);
    if (rules[0] == RULE_RELATIVE || rules[1] == RULE_RELATIVE || rules[2] == RULE_RELATIVE) asks_on(l);
    use(l, to.type->of);
    // Its place where it is now is put on the other before the tick's end
    for (int i = l->linked.count - 1; !all_of(rules, RULE_WORLD) && !all_of(rules, RULE_RELATIVE) && i >= 0; i--) {
        if (strcmp(l->linked.items[i].who, on.own ? me(l) : on.s) != 0) continue;
        if (!l->linked.items[i].world && rules[0] != RULE_WORLD && rules[1] != RULE_WORLD && rules[2] != RULE_WORLD) break;
        SAY(l, call->at, "PUE0010: what it's attached to changes as the tick ends, and a line before this one changes it too: this one alone lets go of what it was on");
        NOTE(l, "leave out the DetachFromActor, or the AttachToActor, before this line");
        return lost(l);
    }
    // One that snaps right after the line that spawns it was spawned there (spawn_snapped)
    const bool moves = !all_of(rules, RULE_WORLD) && !all_of(rules, RULE_RELATIVE) && l->snapped != call;
    const char *const who = by_name(l, call->at, on), *const in = by_name(l, call->at, to);
    const bool sure = to.own || (to.fresh && !to.chosen);
    if (!sure) { // To nothing, or to one that's gone, it isn't attached, and stays on what it was, as in Unreal
        put(l, call->at, "if (%s)", moves ? text("%s.Has<%s>(%s)", world(l, false), part_name(to.type->of), in) : text("%s != default", in));
        put(l, (loc){0}, "{");
        l->depth++;
    }
    const bool leaves = level_parent(l, on.own ? NULL : who) && !on.fresh;
    if (moves || (leaves && all_of(rules, RULE_RELATIVE))) put_rules(l, call->at, on.own ? NULL : who, in, rules);
    acts(l, "changes the match");
    put(l, call->at, "%s.SetParent(%s%s);", typed(of, who), typed(to.type->of, in), all_of(rules, RULE_WORLD) ? "" : ", false");
    if (leaves) put(l, call->at, "PlainParents.Leave(%s, %s);", world(l, true), who);
    if (!on.fresh && !all_of(rules, RULE_WORLD)) put_jump(l, call->at, on.own ? NULL : who, true, in);
    link_changes(l, who, all_of(rules, RULE_WORLD));
    if (!sure) {
        l->depth--;
        put(l, (loc){0}, "}");
    }
    return made("", &t_void);
}

static value detach_call(lowering *l, const expr *call, const char *e, const decl *of)
{
    int rules[3] = {0};
    if (!takes(l, call, 1, 1) || !rules_of(l, call->args.items[0], true, rules)) return lost(l);
    if (rules[2] != RULE_WORLD) resizes(l);
    if (rules[0] == RULE_RELATIVE || rules[1] == RULE_RELATIVE || rules[2] == RULE_RELATIVE) asks_on(l);
    const bool leaves = level_parent(l, e) != NULL;
    if (!all_of(rules, RULE_WORLD) && !all_of(rules, RULE_RELATIVE)) {
        if (too_late(l, call->at, e, call->a->name, true)) return lost(l);
        put_rules(l, call->at, e, NULL, rules);
    } else if (leaves && all_of(rules, RULE_RELATIVE)) put_rules(l, call->at, e, NULL, rules);
    acts(l, "changes the match");
    put(l, call->at, "%s.SetParent(default%s);", typed(of, e ? e : me(l)), all_of(rules, RULE_WORLD) ? "" : ", false");
    if (leaves) put(l, call->at, "PlainParents.Leave(%s, %s);", world(l, true), e ? e : me(l));
    if (!all_of(rules, RULE_WORLD)) put_jump(l, call->at, e, true, NULL);
    link_changes(l, e ? e : me(l), all_of(rules, RULE_WORLD));
    return made("", &t_void);
}

// GetAttachedActors(Riders), those of the class Riders holds; with false for bResetArray after those it had, and with true
// for bRecursivelyIncludeAttachedActors what's attached to them too
static value attached_call(lowering *l, const expr *call, const char *e)
{
    if (!takes(l, call, 1, 3)) return lost(l);
    const value found = lower_expr(l, call->args.items[0]);
    if (found.type->kind != K_LIST || found.type->item->kind != K_OBJECT || !found.type->item->of->simulated || found.type->item->of->component) {
        if (found.type->kind == K_BAD) return lost(l);
        SAY(l, call->args.items[0]->at, "PUE0005: what's attached goes in a TArray of a simulated Actor's class, which says which are looked for");
        NOTE(l, "TArray<AHero*> Riders; GetAttachedActors(Riders);");
        return lost(l);
    }
    bool flags[] = {true, false};
    for (int i = 1; i < call->args.count; i++) {
        const expr *flag = call->args.items[i];
        if (flag->kind != E_BOOL) {
            SAY(l, flag->at, "PUE0005: write true or false here");
            return lost(l);
        }
        flags[i - 1] = !is_false(flag);
    }
    if (!can_change(l, call->args.items[0], found)) return lost(l);
    use(l, found.type->item->of);
    const char *its = text("purrFound%d", ++l->made), *one = text("purrOne%d", l->made), *w = world(l, false), *from = e ? e : me(l);
    if (flags[0]) put(l, call->at, "mut List<Entity> %s = [];", its);
    if (flags[1]) put(l, call->at, "for (var %s = %s.NextUnder(%s, %s, true); %s != default; %s = %s.NextUnder(%s, %s, true))", one, w, from, from, one, one, w, from, one);
    else put(l, call->at, "for (var %s = %s.FirstChild(%s); %s != default; %s = %s.NextSibling(%s))", one, w, from, one, one, w, one);
    put(l, (loc){0}, "{");
    l->depth++;
    put(l, call->at, "if (!%s.Has<%s>(%s)) continue;", w, part_name(found.type->item->of), one);
    if (flags[0]) put(l, call->at, "%s.Add(%s);", its, one);
    else put_change(l, call->at, found, text("if (!%s.Contains(%s)) ", found.entity ? text("purrOther.%s", found.path) : found.s, one), text(".Add(%s)", one)); // One it has already isn't put twice
    l->depth--;
    put(l, (loc){0}, "}");
    if (flags[0]) put_change(l, call->at, found, "", text(" = %s", its));
    return made("", &t_void);
}

// GetRootComponent()->GetRelativeLocation(), where it is on what it's attached to: what the match has of an Actor's root
// beside the Actor's own place. False where `f`, what's called, is nothing of a root's
static bool root_call(lowering *l, const expr *call, const expr *f, value *v)
{
    static const struct {
        const char *name, *field, *on;
        const type *type;
    } reads[] = {
        {"GetRelativeLocation", ".localPosition", "AtOn", &t_vec3}, {"GetRelativeRotation", ".localRotation", "UnrealTurnOn", &t_turn}, {"GetRelativeScale3D", ".localScale", "UnrealSizeOn", &t_vec3}, {"GetRelativeTransform", "", NULL, NULL},
    };
    const bool called = f->a->kind == E_CALL && !f->a->args.count;
    const expr *root = called ? f->a->a : f->a;
    if ((root->kind != E_NAME && root->kind != E_MEMBER) || !str_eq_c(root->name, called ? "GetRootComponent" : "RootComponent")) return false;
    value of = root->kind == E_MEMBER && root->a->kind != E_THIS ? lower_expr(l, root->a) : (value){.s = "", .type = l->m ? pointer_to(l->m->owner) : &bad, .own = true};
    if (of.type->kind != K_OBJECT || is_wheel(of.type) || of.type->of->component) return false;
    if (called) came(l, f->a); // GetRootComponent() itself
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) {
        if (!str_eq_c(f->name, reads[i].name) || !takes(l, call, 0, 0)) continue;
        if (too_late(l, call->at, of.own ? NULL : of.s, f->name, false)) return *v = lost(l), true;
        // Its place, its turn and its scale; or its place and what it's attached to
        if (!of.own && (!reads[i].type || level_parent(l, of.s))) of.s = (char *)(uintptr_t)asked_again(l, of.s, of.type, call->at);
        asks_on(l);
        char *its = text("%s%s", of.own ? place(l, false) : text("%s.Get<Transform>(%s)", world(l, false), of.s), reads[i].field);
        const char *const on = level_parent(l, of.own ? NULL : of.s);
        if (on && !reads[i].type) *v = transform_of(l, text("PlainParents.AtOn(%s, %s.localPosition)", on, its), text("PlainParents.UnrealTurnOn(%s, %s.localRotation)", on, its), text("PlainParents.UnrealSizeOn(%s, %s.localScale)", on, its));
        else if (on) {
            its = text("PlainParents.%s(%s, %s)", reads[i].on, on, its);
            if (reads[i].type == &t_turn) *v = turn_made(l, its);
            else *v = made(its, reads[i].type);
        } else if (!reads[i].type) *v = transform_of(l, text("%s.localPosition", its), text("%s.localRotation", its), text("%s.localScale", its));
        else if (reads[i].type == &t_turn) *v = turn_made(l, its);
        else *v = (value){.s = its, .type = reads[i].type, .simple = true};
        return true;
    }
    SAY(l, call->at, "PUE0006: an Actor's root component is this machine's. Of it the match has where it is on what it's attached to: GetRootComponent()->GetRelativeLocation(), "
        "GetRelativeRotation(), GetRelativeScale3D() and GetRelativeTransform()");
    NOTE(l, "the rest is the Actor's: GetActorLocation(), SetActorRelativeLocation(At), AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform)");
    *v = lost(l);
    return true;
}

// ---------------------------------------------------------------------------
// What an Actor is called for

static void has_bodies(lowering *l)
{
    l->grew |= !l->physics;
    l->physics = true;
}

// SetActorLocation(At) and the rest that are of one value. False where `n` is none of them
static bool move_call(lowering *l, const expr *call, const str n, const char *e, value *v)
{
    enum { LOCATION, ROTATION, SCALE, WHOLE, WORLD_OFFSET, LOCAL_OFFSET, WORLD_TURN, LOCAL_TURN };
    static const struct {
        const char *name;
        const type *type; // NULL for an FTransform
        int what;
        bool own;  // Counted from what it's attached to
        int more;  // 1: how it moves comes after (moved_how), 2: ETeleportType alone
    } moves[] = {
        {"SetActorLocation", &t_vec3, LOCATION, false, 1}, {"SetActorRotation", &t_quat, ROTATION, false, 2}, {"SetActorScale3D", &t_vec3, SCALE, false, 0},
        {"SetActorTransform", NULL, WHOLE, false, 1}, {"SetActorRelativeLocation", &t_vec3, LOCATION, true, 1}, {"SetActorRelativeRotation", &t_quat, ROTATION, true, 1},
        {"SetActorRelativeScale3D", &t_vec3, SCALE, true, 0}, {"SetActorRelativeTransform", NULL, WHOLE, true, 1}, {"AddActorWorldOffset", &t_vec3, WORLD_OFFSET, false, 1},
        {"AddActorLocalOffset", &t_vec3, LOCAL_OFFSET, false, 1}, {"AddActorWorldRotation", &t_quat, WORLD_TURN, false, 1}, {"AddActorLocalRotation", &t_quat, LOCAL_TURN, false, 1},
    };
    size_t i = 0;
    while (i < sizeof moves / sizeof *moves && !str_eq_c(n, moves[i].name)) i++;
    if (i == sizeof moves / sizeof *moves) return false;
    bool jump = false;
    *v = made("", &t_void);
    if (moves[i].more == 1 ? !moved_how(l, call, n, 1, &jump) : !takes(l, call, 1, moves[i].more ? 2 : 1) || !jumps(l, call, 1, &jump)) {
        *v = lost(l);
        return true;
    }
    const loc at = call->at;
    const bool own = moves[i].own;
    if (moves[i].what == SCALE || moves[i].what == WHOLE) resizes(l);
    if (moves[i].what != LOCAL_TURN && too_late(l, at, e, n, !own)) return *v = lost(l), true;
    if (own) asks_on(l);
    if (moves[i].what == LOCAL_OFFSET || moves[i].what == LOCAL_TURN) moves_along(l);
    const char *to = arg(l, call, 0, moves[i].type ? moves[i].type : transform_type(l)), *was = e ? "purrOther" : place(l, true);
    const char *const on = own || moves[i].what == LOCAL_OFFSET || moves[i].what == LOCAL_TURN ? level_parent(l, e) : NULL;
    switch (moves[i].what) {
    case LOCATION: put_place(l, at, e, "float3", own ? "localPosition" : "position", own ? put_on(l, on, e, "PutAt", to) : to); break;
    case ROTATION: put_place(l, at, e, "quaternion", "localRotation", own ? put_on(l, on, e, "UnrealPutTurn", to) : turn_to(l, e, to)); break;
    case SCALE: put_place(l, at, e, "float3", "localScale", own ? put_on(l, on, e, "UnrealPutSize", to) : scale_to(l, e, to)); break;
    case WHOLE: {
        const char *name = text("purrTo%d", ++l->made);
        put(l, at, "%s %s = %s;", type_name(l, transform_type(l), at), name, to);
        const char *turn = text("%s.Rotation", name), *scale = text("%s.Scale3D", name);
        const char *const there = text("%s.Translation", name);
        put_place(l, at, e, "float3", own ? "localPosition" : "position", own ? put_on(l, on, e, "PutAt", there) : there);
        put_place(l, at, e, "quaternion", "localRotation", own ? put_on(l, on, e, "UnrealPutTurn", turn) : turn_to(l, e, turn));
        put_place(l, at, e, "float3", "localScale", own ? put_on(l, on, e, "UnrealPutSize", scale) : scale_to(l, e, scale));
        break;
    }
    case WORLD_OFFSET: put_place(l, at, e, "float3", "position", text("%s.position + %s", was, wrap((value){.s = text("%s", ahead(l, at, e, "float3", to)), .compound = true}))); break;
    case LOCAL_OFFSET:
        // Along its own axes on what it's attached to, as large as that makes it
        if (on) {
            const char *const from = ahead(l, at, e, "PlainParents.Parent", on);
            put_place(l, at, e, "float3", "localPosition", text("%s.localPosition + PlainParents.UnrealAlong(%s, %s.localRotation, %s)", was, from, was, ahead(l, at, e, "float3", to)));
            break;
        }
        if (l->attaches && !link_changed(l, e)) {
            put_place(l, at, e, "float3", "localPosition", text("%s.localPosition + Math.Rotate(%s.localRotation, %s)", was, was, wrap((value){.s = text("%s", ahead(l, at, e, "float3", to)), .compound = true})));
            break;
        }
        put_place(l, at, e, "float3", "position", text("%s.position + %s", was, ahead(l, at, e, "float3", text("Math.Rotate(%s, %s)", turn_of(l, e), to)))); break;
    case WORLD_TURN: put_place(l, at, e, "quaternion", "localRotation", text("Math.Normalize(%s)", turn_to(l, e, text("Math.Mul(%s, %s)", to, turn_of(l, e))))); break;
    default:
        if (on) {
            const char *const from = ahead(l, at, e, "PlainParents.Parent", on);
            put_place(l, at, e, "quaternion", "localRotation", text("Math.Normalize(PlainParents.UnrealTurned(%s, %s.localRotation, %s))", from, was, ahead(l, at, e, "quaternion", to)));
            break;
        }
        put_place(l, at, e, "quaternion", "localRotation", text("Math.Normalize(Math.Mul(%s.localRotation, %s))", was, ahead(l, at, e, "quaternion", to))); break;
    }
    if (jump) put_jump(l, at, e, false, NULL);
    return true;
}

// SetActorLocationAndRotation(At, Turn), and TeleportTo(At, Turn), which is a jump
static value both_call(lowering *l, const expr *call, const str n, const char *e)
{
    bool jump = str_eq_c(n, "TeleportTo");
    if (jump ? !takes(l, call, 2, 4) : !moved_how(l, call, n, 2, &jump)) return lost(l);
    if (too_late(l, call->at, e, n, true)) return lost(l);
    if (str_eq_c(n, "TeleportTo") && call->args.count > 2 && !is_false(call->args.items[2])) {
        SAY(l, call->args.items[2]->at, "PUE0005: TeleportTo tests nothing in the match: write false here, or leave it out");
        NOTE(l, "ask what's there first: TArray<ASimulatedActor*> There; if (!Match::SphereOverlapActors(There, At, 50, this)) TeleportTo(At, GetActorRotation());");
        return lost(l);
    }
    put_place(l, call->at, e, "float3", "position", arg(l, call, 0, &t_vec3));
    put_place(l, call->at, e, "quaternion", "localRotation", turn_to(l, e, arg(l, call, 1, &t_quat)));
    if (jump) put_jump(l, call->at, e, false, NULL);
    return made("", &t_void);
}

// A statement done, or a value: what Unreal's Actor says of its place, and what the match has it do. `e`: another
// entity, NULL for this one. `of`: its class
static bool actor_call(lowering *l, const expr *call, const str n, const char *e, const decl *of, value *v)
{
    static const struct {
        const char *name, *axis;
    } ways[] = {{"GetActorForwardVector", "float3(1, 0, 0)"}, {"GetActorRightVector", "float3(0, 1, 0)"}, {"GetActorUpVector", "float3(0, 0, 1)"}};
    static const char *const places[] = {"GetActorForwardVector", "GetActorRightVector", "GetActorUpVector", "GetActorQuat", "GetActorRotation", "GetActorLocation", "GetActorScale3D", "GetActorTransform"};
    const int args = call->args.count;
    for (size_t i = 0; l->linked.count && i < sizeof places / sizeof *places; i++)
        if (str_eq_c(n, places[i]) && too_late(l, call->at, e, n, true)) return *v = lost(l), true;
    for (size_t i = 0; i < 3; i++) {
        if (!str_eq_c(n, ways[i].name)) continue;
        *v = made(text("Math.Rotate(%s, %s)", turn_of(l, e), ways[i].axis), &t_vec3);
        return true;
    }
    if (str_eq_c(n, "GetActorQuat")) *v = made(turn_of(l, e), &t_quat);
    else if (str_eq_c(n, "GetActorRotation")) *v = turn_made(l, turn_of(l, e));
    else if (str_eq_c(n, "GetActorEnableCollision") && args == 0) {
        has_bodies(l);
        *v = made(text("!%s.Has<Box3D.Off>(%s)", world(l, false), e ? e : me(l)), &t_bool);
    } else if (str_eq_c(n, "GetActorLocation")) *v = (value){.s = text("%s", location_of(l, e)), .type = &t_vec3, .simple = true};
    else if (str_eq_c(n, "GetActorScale3D")) *v = (value){.s = text("%s", scale_of(l, e)), .type = &t_vec3, .simple = !l->attaches, .compound = l->attaches};
    else if (str_eq_c(n, "GetActorTransform")) {
        const char *at = location_of(l, e), *turn = turn_of(l, e);
        *v = transform_of(l, at, turn, scale_of(l, e));
    } else if (str_eq_c(n, "GetAttachParentActor") && args == 0) *v = made(text("%s.Parent(%s)", world(l, false), e ? e : me(l)), pointer_to(cpp_find(&l->prog, str_from("ASimulatedActor"))));
    else if (str_eq_c(n, "IsAttachedTo") && args == 1) {
        const char *other = passed_by(l, call, 0, "IsAttachedTo(Seat)", NULL);
        l->uses_attached = true;
        *v = other ? made(text("UnrealIsAttachedTo(%s, %s, %s)", world(l, false), e ? e : me(l), other), &t_bool) : lost(l);
    } else if (str_eq_c(n, "GetAttachedActors")) *v = attached_call(l, call, e);
    else if (str_eq_c(n, "DetachFromActor")) *v = detach_call(l, call, e, of);
    else if (str_eq_c(n, "SetActorLocationAndRotation") || str_eq_c(n, "TeleportTo")) *v = both_call(l, call, n, e);
    else if (move_call(l, call, n, e, v)) return true;
    else {
        if (str_eq_c(n, "GiveOwnership") && args == 1) put(l, call->at, "%s.Add(Owner { player = %s });", typed(of, e ? e : me(l)), arg(l, call, 0, &t_player));
        else if (str_eq_c(n, "RemoveOwnership") && args == 0) put(l, call->at, "%s.Remove(Owner);", typed(of, e ? e : me(l)));
        else if (str_eq_c(n, "Destroy") && args == 0) {
            if (!e) end_timers(l, call->at);
            put_destroy(l, call->at, e ? e : me(l));
        } else if (str_eq_c(n, "SetActorEnableCollision") && args == 1) {
            has_bodies(l);
            l->uses_off = true;
            put(l, call->at, "UnrealEnableCollision(%s, %s, %s);", world(l, false), e ? e : me(l), arg(l, call, 0, &t_bool));
        } else return false;
        *v = made("", &t_void);
    }
    return true;
}

// ---------------------------------------------------------------------------
// The Purr of it

// Before the project's own methods, so that one that starts to simulate and lets go in the same tick isn't spoken of
static void put_loose(lowering *l)
{
    static const char *const glue[] = {
        "// A body that simulates goes by its physics alone, as in Unreal, so its Actor is attached to nothing",
        "system UnrealLoose(Box3D.Body body, World world)",
        "{",
        "    if (body.type != Box3D.BodyType.Dynamic || world.Parent(this) == default) return;",
        "    if (world.Get<Box3D.Wheel>(Expected(this, \"An Actor whose body simulates physics was attached to another. In the match, as in Unreal, it isn't carried, so it was let go of. Call SetSimulatePhysics(false) on its Purr Body before AttachToActor.\")).radius > 0) return; // It has none, which says so",
        "    this.SetParent(default);",
        "}",
        "",
    };
    if (l->attaches && l->physics) PUT_LINES(l, glue);
}

// Before the project's own methods too, as put_loose
static void put_level_loose(lowering *l)
{
    static const char *const glue[] = {
        "// A body that simulates goes by its physics alone, as in Unreal, so its Actor is attached to nothing in the level",
        "system UnrealLooseInLevel(Box3D.Body body, with PlainParents.Parent)",
        "{",
        "    if (body.type == Box3D.BodyType.Dynamic) this.Remove(PlainParents.Parent);",
        "}",
        "",
    };
    if (l->level_parents && l->physics) PUT_LINES(l, glue);
}

// What the plugin is told, so that it writes where the others stand (PurrBuild.cpp)
static void say_level_parents(lowering *l)
{
    if (l->said && l->asks_on) sb_put(&l->held, "places-on\n"); // So the plugin writes where what an Actor is attached to stands
    else if (l->said && l->moves_on) sb_put(&l->held, "moves-on\n"); // ...of one that has another size
    if (l->said && l->level_parents) sb_put(&l->held, "level-parents\n");
}

static void put_attached(lowering *l)
{
    static const char *const above[] = {
        "// The scale of what it's attached to, all the way up, as Unreal counts it",
        "float3 UnrealScaleAbove(World world, Entity e)",
        "{",
        "    mut float3 scale = float3(1, 1, 1);",
        "    for (var up = world.Parent(e); up != default; up = world.Parent(up))",
        "        if (world.TryGet<Transform>(up, out var at)) scale = scale * at.localScale;",
        "    return scale;",
        "}",
        "",
        "float3 UnrealScaleIn(World world, Entity e)",
        "{",
        "    Expected(e);",
        "    return world.TryGet<Transform>(e, out var at) ? at.localScale * UnrealScaleAbove(world, e) : float3(1, 1, 1);",
        "}",
        "",
        "float3 UnrealOver(float3 a, float3 b) { return float3(b.x == 0 ? 0 : a.x / b.x, b.y == 0 ? 0 : a.y / b.y, b.z == 0 ? 0 : a.z / b.z); }",
        "",
        "// The turn an Actor has in the level, its own to the bit where it's attached to nothing",
        "quaternion UnrealTurnOf(World world, Entity e, Transform at)",
        "{",
        "    return world.Parent(e) == default ? at.localRotation : Math.Normalize(UnrealTurned(world.ParentTurn(e), world.ParentFlips(e), at.localRotation));",
        "}",
        "",
    };
    static const char *const under[] = {
        "// A place in the level, as one on what stands there, turned so and that large",
        "float3 UnrealUnder(float3 there, quaternion turn, float3 scale, float3 at) { return UnrealOver(Math.Rotate(Math.Inverse(turn), at - there), scale); }",
        "",
    };
    static const char *const on[] = {
        "// The place in the level that's `at` on what stands there",
        "float3 UnrealOn(float4x4 on, float3 at) { return on.c3.xyz + on.c0.xyz * at.x + on.c1.xyz * at.y + on.c2.xyz * at.z; }",
        "",
    };
    static const char *const placed_on[] = {
        "// One that's spawned on another has its body there from the start, and isn't brought there over a step",
        "event(Spawned) UnrealPlaceOn(mut Box3D.Body body, Transform at, World world)",
        "{",
        "    if (world.Parent(this) == default) return;",
        "    body.position = at.position;",
        "    body.rotation = UnrealTurnOf(world, this, at);",
        "}",
        "",
    };
    static const char *const keeps[] = {
        "// One spawned on another that keeps the scale it has in the level: SnapToTargetNotIncludingScale",
        "component UnrealKeepsScale { }",
        "",
        "event(Spawned) UnrealKeepScale(with UnrealKeepsScale, mut Transform at, World world) { at.localScale = UnrealOver(at.localScale, UnrealScaleAbove(world, this)); }",
        "",
    };
    static const char *const attached[] = {
        "bool UnrealIsAttachedTo(World world, Entity e, Entity other)",
        "{",
        "    Expected(e);",
        "    if (other == default) return false;",
        "    for (var up = world.Parent(e); up != default; up = world.Parent(up))",
        "        if (up == other) return true;",
        "    return false;",
        "}",
        "",
    };
    static const char *const jump[] = {
        "// Its body, where it has one, there already, so that it isn't sent there over the step",
        "void UnrealJumpBody(mut World world, Entity e, float3 at, quaternion turn)",
        "{",
        "    if (!world.Has<Box3D.Body>(e)) return;",
        "    world.Edit<Box3D.Body>(e, body)",
        "    {",
        "        body.position = at;",
        "        body.rotation = turn;",
        "    }",
        "}",
        "",
    };
    static const char *const relink[] = {
        "// Its place is already the one on what it's attached to from the tick's end on, and what it's attached to isn't yet: the",
        "// two make a place it's never at, so its body, which is where it's to be or on its way, isn't sent there in this tick, and",
        "// neither are those of what it carries (UnrealToBody)",
        "void UnrealRelink(mut World world, Entity e, Time time)",
        "{",
        "    if (world.Has<ASimulatedActor>(e)) world.Edit<ASimulatedActor>(e, its) { its.Relinked = time.tick; }",
        "}",
        "",
        "bool UnrealRelinks(World world, Entity e, Time time)",
        "{",
        "    for (mut var up = e; up != default; up = world.Parent(up))",
        "        if (world.TryGet<ASimulatedActor>(up, out var its) && its.Relinked == time.tick) return true;",
        "    return false;",
        "}",
        "",
    };
    static const char *const carried[] = {
        "// Its body, where it has one, goes there over the step, pushing what's in its way",
        "void UnrealSendBody(mut World world, Entity e, float3 at, quaternion turn)",
        "{",
        "    if (world.Has<Box3D.Target>(e)) world.Edit<Box3D.Target>(e, to) { to = Box3D.Target { position = at, rotation = turn, moves = true, turns = true }; }",
        "}",
        "",
        "float4x4 UnrealMatrixOf(Transform at) { return float4x4.TRS(at.localPosition, Math.Normalize(at.localRotation), at.localScale); }",
        "",
        "// The bodies of what's attached to one that's put `there`, turned so and flipped along `signs`, go with it, at any depth:",
        "// `jump`, they're there already, or over the step",
        "void UnrealPutCarried(mut World world, Entity on, float4x4 there, quaternion turn, float3 signs, bool jump)",
        "{",
        "    for (var one = world.FirstChild(on); one != default; one = world.NextSibling(one))",
        "    {",
        "        if (!world.TryGet<Transform>(one, out var at)) continue;",
        "        float4x4 its = Math.Mul(there, UnrealMatrixOf(at));",
        "        quaternion turned = Math.Normalize(UnrealTurned(turn, signs, at.localRotation));",
        "        if (world.TryGet<Box3D.Body>(one, out var body) && body.type == Box3D.BodyType.Kinematic)",
        "        {",
        "            if (jump) UnrealJumpBody(world, one, its.c3.xyz, turned);",
        "            else UnrealSendBody(world, one, its.c3.xyz, turned);",
        "        }",
        "        UnrealPutCarried(world, one, its, turned, signs * UnrealFlips(at.localScale), jump);",
        "    }",
        "}",
        "",
    };
    static const char *const off[] = {
        "// Its body is out of the match while it's off: nothing meets it and no trace finds it",
        "void UnrealEnableCollision(World world, Entity e, bool on)",
        "{",
        "    if (!world.Has<Box3D.Body>(e) && !world.Get<Box3D.Body>(Expected(e, \"SetActorEnableCollision was called on an Actor with no body in the match, so nothing met it before. Add a Purr Body component to it.\")).rewind) return;",
        "    if (on) e.Remove(Box3D.Off);",
        "    else if (!world.Has<Box3D.Off>(e)) e.Add(Box3D.Off { });",
        "}",
        "",
    };
    if (l->uses_off) PUT_LINES(l, off);
    if (l->attaches) {
        PUT_LINES(l, above);
        if (l->said) sb_put(&l->held, "attaches\n"); // So the plugin writes what a level's Actors are attached to
    }
    if (l->attaches && l->physics) PUT_LINES(l, placed_on);
    if (l->keeps_scale) PUT_LINES(l, keeps);
    if (l->uses_under) PUT_LINES(l, under);
    if (l->uses_on) PUT_LINES(l, on);
    if (l->uses_attached) PUT_LINES(l, attached);
    if ((l->uses_jump || l->carries) && l->physics) PUT_LINES(l, jump);
    if (l->carries) PUT_LINES(l, carried);
    if (l->relinks) PUT_LINES(l, relink);
}
