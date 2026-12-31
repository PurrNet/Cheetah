// An Actor of the level whose class isn't simulated, a Target Point or a mesh dragged in, that a UPROPERTY of a simulated
// class is set to: TObjectPtr<AActor> Spot. Where the match's code reads that UPROPERTY, the editor has what it's set to in
// the match (PurrBuild.cpp): an entity with its place, its tags and its collision, and PurrPlainActor, which says whose it is.
// To the match's code that's an Actor as any other, with nothing of its own class's.
//
// A UPROPERTY of such a class that simulated code names nowhere is this machine's alone, as one of a collision component is.
// Included by lower.c.

static bool holds_plain(const type *t)
{
    if (t->kind == K_MAP && holds_plain(t->key)) return true;
    if (t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET) return holds_plain(t->item);
    return t->kind == K_OBJECT && t->plain;
}

// A UPROPERTY the match's code names
static void asks(lowering *l, const field *f)
{
    asks_collider(l, f);
    asks_scene(l, f);
    asks_area(l, f);
    asks_smart(l, f);
    if (!l->avoids && of_avoidance(l, f)) l->avoids = l->grew = true;
    if (!holds_plain(f->type)) return;
    l->grew |= !f->asked || !l->plains;
    ((field *)(uintptr_t)f)->asked = l->plains = true;
}

// Whether a class's UPROPERTY is of what the match has only where its code names it, and none does
static bool unasked(const field *f)
{
    return !f->asked && (holds_placed(f->type) || holds_plain(f->type) || holds_area(f->type));
}

// Cast<ASimulatedActor>(Spot), nullptr where its class isn't simulated
static value simulated_one(lowering *l, const value v, const loc at)
{
    if (!l->plains) return seen_as(l, v.s, every_actor(l), at);
    const char *const e = asked_again(l, v.s, v.type, at);
    value one = made(text("(%s.Has<ASimulatedActor>(%s) && !%s.Has<PurrPlainActor>(%s) ? %s : default)", world(l, false), e, world(l, false), e, e), pointer_to(every_actor(l)));
    one.asked = true;
    return one;
}

// What only its own class has: Spot->Opens
static void say_plain(lowering *l, const loc at, const type *t, const str n)
{
    SAY(l, at, "PUE0007: an " STR_FMT " has no '" STR_FMT "' simulated code can read: the match has its place, its tags and its collision", STR_ARG(t->name), STR_ARG(n));
    if (str_eq_c(t->name, "AActor")) NOTE(l, "a member is its class's: name that, a class that derives from ASimulatedActor, as in TObjectPtr<ADoor> Door, or ask for it with Cast<ADoor>(...)");
    else NOTE(l, "to have more of it in the match, make " STR_FMT " derive from ASimulatedActor", STR_ARG(t->name));
}

static void put_plains(lowering *l)
{
    if (!l->plains) return;
    put(l, (loc){0}, "component PurrPlainActor { long Which; int stream; } // An Actor of the level whose class isn't simulated");
    put(l, (loc){0}, "");
}
