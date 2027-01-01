// Part of check.c: where a game's ticks run against the steps that take what they write and give what they read (the
// physics step, the animator's), once for every engine's front end.
//
// A front end writes [Tick] on each system it makes of a method a developer has run every tick, and beside it only the
// orders the developer wrote. A package says on its own components which step is concerned:
//
//   [Before(PhysicsStages.Step)] component Body         a tick that changes one runs before that step, so what it writes
//                                                       is what this tick steps from
//   [Before(PhysicsStages.Step)] singleton Physics      ...and one that asks for it at all
//   [Before(AnimatorStages.Step), After(AnimatorStages.Step)] component Animated
//                                                       ...and one that only reads one runs after: it reads what this
//                                                       tick played
//   [After(AnimatorStages.Step), Before(AnimatorStages.Taken)] component Posed
//                                                       a component the step gives and doesn't take: it gives its entity's
//                                                       Transform too, and one that reads or moves that runs after
//                                                       (tick_places.inc). Taken takes what they moved, so one that moves
//                                                       it, or says itself that it's after Step, runs before Taken
//
// [After(Tick)] on a system that is no tick itself puts it after every one, whichever side of a step that is on, as a game's
// timers are: naming each in every class's timers was half of the text of a game of many classes. A [Stage] of the ticks' own
// would say it too, but a tick with one is where that says it is, and on no side of a step.
//
// What the developer ordered comes first: a tick their orders put on a step's other side stays there. Everything below
// is an edge added only where the orders so far allow it, so none of it can make a loop: a loop is always of the
// developer's own orders, and schedule() says it.

typedef struct tick_step {
    decl *enumeration;
    const enum_member *member;
    int begin;  // Its first boundary node; its end is the next
    bool gives; // Some component's readers run after it
    bool places; // ...and some component's entity is where it puts it
    bool takes_places; // It takes where code put such an entity since the step that places it
} tick_step;

typedef struct tick_order {
    program *prog;
    int count;                 // The systems, which are the first nodes
    order_graph next;          // What runs after each node
    VEC(order_node) prev;      // ...and before it
    VEC(order_node) said;      // Of a system: what it says itself it runs before
    VEC(tick_step) steps;
    bool *after, *before;      // By node: scratch, of the step or the tick at hand
    const uint8_t *placed;     // Of a system: what it does with an entity a step places (tick_places.inc), or NULL
    int *stack;
} tick_order;

static void tick_link(tick_order *o, const int from, const int to)
{
    order_edge(&o->next, from, to);
    vec_push(o->prev.items[to].next, from);
}

// Marks every node `from` reaches by `edges`, itself too, but through those marked already
static void tick_reach(const tick_order *o, const order_node *edges, const int from, bool *reached)
{
    if (reached[from]) return;
    int count = 0;
    reached[from] = true;
    o->stack[count++] = from;
    while (count) {
        const order_node *node = &edges[o->stack[--count]];
        for (int i = 0; i < node->next.count; i++) {
            const int to = node->next.items[i];
            if (reached[to]) continue;
            reached[to] = true;
            o->stack[count++] = to;
        }
    }
}

static void tick_clear(const tick_order *o, bool *reached)
{
    memset(reached, 0, sizeof(bool) * (size_t)o->next.nodes.count);
}

// The step an ordering attribute's argument names, added where it's new
static void tick_step_of(tick_order *o, decl *enumeration, const enum_member *member, const bool gives)
{
    for (int i = 0; i < o->steps.count; i++) {
        if (o->steps.items[i].member != member) continue;
        o->steps.items[i].gives |= gives;
        return;
    }
    const tick_step made = {enumeration, member, 0, gives, false, false};
    vec_push(o->steps, made);
}

// Whether `d` has the attribute `name` ("Before", "After", "Tick") naming the step
static bool names_member(const decl *d, const char *name, const enum_member *member)
{
    for (int a = 0; a < d->attributes.count; a++) {
        const attribute *attr = &d->attributes.items[a];
        if (!str_eq_c(attr->name, name)) continue;
        for (int k = 0; k < attr->args.count; k++) {
            if (attr->args.items[k].enum_member == member) return true;
        }
    }
    return false;
}

static bool names_step(const decl *d, const char *name, const tick_step *step) { return names_member(d, name, step->member); }

// What a tick does with the match's values the step is concerned with, itself or through the functions it hands its
// World to: 2 where it's to run before the step, 1 where it only reads what the step gives, 0 for neither. An Add or a
// Remove isn't one: the tick's end applies it, whichever side of the step says it. Nor is a Has, or a filter that asks
// whether it's there: the step gives what it holds.
static int tick_use(const decl *d, const tick_step *step)
{
    if (names_step(d, "Tick", step)) return 2; // (The front end knows: a Transform written on an object with a body)
    int use = 0;
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (!param_binding(p) || p->verified || p->previous) continue;
        if (p->type.kind == TY_SINGLETON) {
            if (names_step(p->type.decl, "Before", step)) return 2;
        } else if (p->type.kind == TY_COMPONENT) {
            if (p->mode == PARAM_MUT && names_step(p->type.decl, "Before", step)) return 2;
            if (names_step(p->type.decl, "After", step)) use = 1;
        }
    }
    for (int i = 0; i < d->world_uses.count; i++) {
        const world_use *u = &d->world_uses.items[i];
        if (u->writes && names_step(u->component, "Before", step)) return 2;
        if ((u->takes_value || u->query_read) && names_step(u->component, "After", step)) use = 1;
    }
    return use;
}

// The step, as an order of the tick's own (order_phases reads it beside its attributes)
static void tick_placed(tick_order *o, const int tick, const tick_step *step, const bool before)
{
    decl *d = o->prog->systems.items[tick];
    const placed_step placed = {step->enumeration, step->member, before};
    vec_push(d->placed_steps, placed);
    if (before) tick_link(o, tick, step->begin);
    else tick_link(o, step->begin + 1, tick);
}

// Whether a tick says itself that it runs before the step or a tick that will (`uses`: 2 and not `o->after`), by its
// own [Before]s and those of what they name. Of two that name each other the one whose attribute says so gives way.
static bool tick_says_before(const tick_order *o, const int tick, const tick_step *step, const int *uses, bool *seen)
{
    tick_clear(o, seen);
    tick_reach(o, o->said.items, tick, seen);
    if (seen[step->begin]) return true;
    for (int i = 0; i < o->count; i++) {
        if (i != tick && seen[i] && uses[i] == 2 && !o->after[i]) return true;
    }
    return false;
}

// Whether a tick is one whose moves `step` takes: it moves an entity a step places, or says itself it's after that step
static bool tick_taken(const tick_order *o, const int tick, const tick_step *step)
{
    if (!step->takes_places) return false;
    if (o->placed && (o->placed[tick] & PLACED_MOVED)) return true;
    for (int i = 0; i < o->steps.count; i++) {
        if (o->steps.items[i].places && names_step(o->prog->systems.items[tick], "After", &o->steps.items[i])) return true;
    }
    return false;
}

static void place_at_step(tick_order *o, const tick_step *step, int *uses, bool *seen)
{
    decl **ticks = o->prog->systems.items;
    int readers = 0;
    for (int i = 0; i < o->count; i++) {
        const bool free = ticks[i]->tick && !ticks[i]->order_enum;
        uses[i] = free ? tick_use(ticks[i], step) : 0;
        if (!uses[i] && free && step->places && o->placed && o->placed[i]) uses[i] = 1;
        if (free && tick_taken(o, i, step)) uses[i] = 2;
        readers += uses[i] == 1;
    }
    tick_clear(o, o->after);
    tick_clear(o, o->before);
    tick_reach(o, o->next.nodes.items, step->begin, o->after);
    tick_reach(o, o->prev.items, step->begin + 1, o->before);
    // Those that read what it gives, after it: first those nothing keeps back, as one of them can put a tick another
    // waits for on the step's other side
    for (bool more = readers > 0; more;) {
        more = false;
        for (int i = 0; i < o->count; i++) {
            if (uses[i] != 1 || o->before[i] || tick_says_before(o, i, step, uses, seen)) continue;
            uses[i] = 0;
            if (names_step(ticks[i], "After", step)) continue;
            tick_placed(o, i, step, false);
            tick_reach(o, o->next.nodes.items, i, o->after);
            more = true;
        }
    }
    for (int i = 0; i < o->count; i++) {
        if (uses[i] == 2 && !o->after[i] && !names_step(ticks[i], "Before", step)) tick_placed(o, i, step, true);
    }
}

// Before the systems' phases become orders between them (order_phases)
static void place_ticks(const checker *c)
{
    program *prog = c->prog;
    tick_order o = {.prog = prog, .count = prog->systems.count};
    decl **systems = prog->systems.items;
    bool any = false;
    for (int i = 0; i < o.count && !any; i++) any = systems[i]->tick != TICK_NONE;
    if (!any) return;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        const bool of_system = d->kind == DECL_SYSTEM && d->tick;
        if (d->kind != DECL_COMPONENT && d->kind != DECL_SINGLETON && !of_system) continue;
        for (int a = 0; a < d->attributes.count; a++) {
            const attribute *attr = &d->attributes.items[a];
            if (of_system && !str_eq_c(attr->name, "Tick")) continue;
            for (int k = 0; k < attr->args.count; k++) {
                const qname *q = &attr->args.items[k];
                if (q->enum_member) tick_step_of(&o, q->decl, q->enum_member, !of_system && str_eq_c(attr->name, "After"));
            }
        }
    }

    const comp_mask places = placing_components(prog);
    for (int i = 0; i < prog->components.count; i++) {
        for (int k = 0; mask_has(places, i) && k < o.steps.count; k++) {
            const bool before = names_step(prog->components.items[i], "Before", &o.steps.items[k]);
            o.steps.items[k].places |= !before && names_step(prog->components.items[i], "After", &o.steps.items[k]);
            o.steps.items[k].takes_places |= before;
        }
    }
    o.placed = mask_any(places) ? ticks_using_placed(c) : NULL;

    for (int i = 0; i < o.count; i++) {
        const order_node node = {0};
        vec_push(o.next.nodes, node);
    }
    for (int i = 0; i < o.count; i++) phase_edges(&o.next, systems[i], i);
    for (int i = 0; i < o.steps.count; i++) {
        tick_step *step = &o.steps.items[i];
        step->begin = phase_begin(&o.next, step->enumeration, step->member, NULL);
    }
    for (int i = 0; i < o.next.nodes.count; i++) {
        const order_node node = {0};
        vec_push(o.prev, node);
        vec_push(o.said, node);
    }
    for (int i = 0; i < o.next.nodes.count; i++) {
        for (int k = 0; k < o.next.nodes.items[i].next.count; k++) vec_push(o.prev.items[o.next.nodes.items[i].next.items[k]].next, i);
    }
    for (int i = 0; i < o.count; i++) {
        for (int k = 0; k < systems[i]->after.count; k++) {
            const decl *earlier = systems[i]->after.items[k];
            if (earlier->index >= 0 && earlier->index < o.count && systems[earlier->index] == earlier) tick_link(&o, earlier->index, i);
        }
        for (int a = 0; a < systems[i]->attributes.count; a++) {
            const attribute *attr = &systems[i]->attributes.items[a];
            if (!str_eq_c(attr->name, "Before")) continue;
            for (int k = 0; k < attr->args.count; k++) {
                const qname *q = &attr->args.items[k];
                const int to = q->ticks ? ticks_begin(&o.next) : q->enum_member ? phase_begin(&o.next, q->decl, q->enum_member, NULL)
                    : q->decl && q->decl->index >= 0 && q->decl->index < o.count && systems[q->decl->index] == q->decl ? q->decl->index : -1;
                if (to >= 0) vec_push(o.said.items[i].next, to);
            }
        }
    }
    o.after = arena_alloc(sizeof(bool) * (size_t)o.next.nodes.count);
    o.before = arena_alloc(sizeof(bool) * (size_t)o.next.nodes.count);
    o.stack = arena_alloc(sizeof(int) * (size_t)o.next.nodes.count);
    bool *seen = arena_alloc(sizeof(bool) * (size_t)o.next.nodes.count);
    int *uses = arena_alloc(sizeof(int) * (size_t)o.count);

    // [Tick(First)]: before every tick but those that are first too, and those its own orders put before it
    for (int i = 0; i < o.count; i++) {
        if (systems[i]->tick != TICK_FIRST) continue;
        tick_clear(&o, o.before);
        tick_reach(&o, o.prev.items, i, o.before);
        for (int k = 0; k < o.count; k++) {
            if (!systems[k]->tick || systems[k]->tick == TICK_FIRST || o.before[k]) continue;
            order_after(systems[k], systems[i]);
            tick_link(&o, i, k);
            vec_push(o.said.items[i].next, k);
        }
    }
    // A step that gives something comes before those that don't: what an animator played moves bodies. The packages'
    // files are in that order already, so this only says which side of the first a tick after the second is on.
    for (int i = 0; i < o.steps.count; i++) {
        for (int k = 0; k < o.steps.count; k++) {
            const tick_step *gives = &o.steps.items[i], *takes = &o.steps.items[k];
            if (!gives->gives || takes->gives) continue;
            tick_clear(&o, o.after);
            tick_reach(&o, o.next.nodes.items, takes->begin, o.after);
            if (!o.after[gives->begin]) tick_link(&o, gives->begin + 1, takes->begin);
        }
    }
    for (int gives = 1; gives >= 0; gives--) {
        for (int i = 0; i < o.steps.count; i++) {
            if (o.steps.items[i].gives == (gives == 1)) place_at_step(&o, &o.steps.items[i], uses, seen);
        }
    }
    // [Tick(Last)]: after every tick but those that are last too, and those it's before: by its own orders, or since
    // they're after a step it's before
    for (int i = 0; i < o.count; i++) {
        if (systems[i]->tick != TICK_LAST) continue;
        tick_clear(&o, o.after);
        tick_reach(&o, o.next.nodes.items, i, o.after);
        for (int k = 0; k < o.count; k++) {
            if (!systems[k]->tick || systems[k]->tick == TICK_LAST || o.after[k]) continue;
            order_after(systems[i], systems[k]);
            tick_link(&o, k, i);
        }
    }
}

// Whether `q`, in an After or a Before of `d`, is 'Tick': every system that has it (ticks_begin)
static bool names_ticks(const decl *d, qname *q, const bool before)
{
    if (!str_eq_c(q->text, "Tick") || q->has_signature || d->is_view || d->is_handler) return false;
    q->ticks = true;
    for (int a = 0; a < d->attributes.count; a++) {
        if (!str_eq_c(d->attributes.items[a].name, "Tick")) continue;
        diag_error_rule(q->name_at, "a system with Tick can't run %s every one that has it: it's one itself", before ? "before" : "after");
        diag_note("write '[Tick(%s)]', which puts it %s the others", before ? "First" : "Last", before ? "before" : "after");
        break;
    }
    return true;
}

// [Tick], [Tick(First)], [Tick(Last)] and [Tick(PhysicsStages.Step)], which a front end writes on the systems it makes
// of a developer's ticks (place_ticks)
static void check_tick_attribute(checker *c, decl *d, attribute *attr)
{
    if (d->kind != DECL_SYSTEM || d->is_view || d->is_handler) {
        diag_error_rule(attr->at, "Tick only works on systems, not '" STR_FMT "'", STR_ARG(d->name));
        return;
    }
    if (d->tick) {
        diag_error_rule(attr->at, "'" STR_FMT "' has two Tick attributes", STR_ARG(d->name));
        diag_note("write them as one: '[Tick(Last, PhysicsStages.Step)]'");
        return;
    }
    d->tick = TICK_ANY;
    if (attr->values.count) {
        diag_error_rule(attr->values.items[0]->at, "Tick takes First, Last or a step: '[Tick]', '[Tick(Last)]', '[Tick(PhysicsStages.Step)]'");
        return;
    }
    for (int i = 0; i < attr->args.count; i++) {
        qname *q = &attr->args.items[i];
        const bool first = str_eq_c(q->text, "First");
        if (first || str_eq_c(q->text, "Last")) {
            if (d->tick != TICK_ANY) diag_error_rule(q->at, "'" STR_FMT "' can't be both First and Last: keep one", STR_ARG(d->name));
            d->tick = first ? TICK_FIRST : TICK_LAST;
        } else if (!resolve_order_member(c, d, q, false) && !q->enum_member) {
            diag_error_rule(q->at, "Tick takes First, Last or a step, and '" STR_FMT "' is none of them", STR_ARG(q->text));
            diag_note("write '[Tick]', '[Tick(First)]', '[Tick(Last)]' or '[Tick(PhysicsStages.Step)]'");
        }
    }
}

// [Before(PhysicsStages.Step)] and [After(AnimatorStages.Step)] on a component or a singleton of the match: the step
// that takes, or gives, what it holds (place_ticks)
static void check_step_attribute(checker *c, decl *d, attribute *attr, const bool before)
{
    if (d->is_local || d->is_scene || (d->kind == DECL_SINGLETON && !before)) {
        diag_error_rule(attr->at, "'" STR_FMT "' names a step on a match component%s, not '" STR_FMT "'", STR_ARG(attr->name),
                   before ? " or singleton" : "", STR_ARG(d->name));
        return;
    }
    if (!attr->args.count) {
        diag_error_rule(attr->at, "'" STR_FMT "' needs the step that %s '" STR_FMT "', like [" STR_FMT "(PhysicsStages.Step)]",
                   STR_ARG(attr->name), before ? "takes" : "gives", STR_ARG(d->name), STR_ARG(attr->name));
        return;
    }
    for (int k = 0; k < attr->args.count; k++) {
        qname *q = &attr->args.items[k];
        if (resolve_order_member(c, d, q, false) || q->enum_member) continue;
        diag_error_rule(attr->at, "'" STR_FMT "' only works on systems, views and event handlers, not '" STR_FMT "'", STR_ARG(attr->name),
                   STR_ARG(d->name));
        diag_note("on a component it names the step that %s it, like [" STR_FMT "(PhysicsStages.Step)], and '" STR_FMT "' is none",
                  before ? "takes" : "gives", STR_ARG(attr->name), STR_ARG(q->text));
        return;
    }
}
