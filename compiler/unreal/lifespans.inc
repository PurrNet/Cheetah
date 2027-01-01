// SetLifeSpan(3), GetLifeSpan() and InitialLifeSpan: how long an Actor of the match lasts, by Unreal's own names.
// It's a component of its own, `UnrealLifeSpan`, which only the Actors that may have one get: a
// class's, where simulated code sets or asks it of that class ("life" in game.fields), and any whose InitialLifeSpan the
// plugin found set (--life-spans). One system ends them all, but for a class that overrides LifeSpanExpired, whose own
// calls that (put_life_span_body). Included by lower.c, after timers.inc.

static value life_span_of(lowering *l, const decl *of, const char *e, const bool writes)
{
    ((decl *)(uintptr_t)of)->lives = true;
    l->grew |= !l->lives;
    l->lives = true;
    if (e) return made(text("%s.Get<UnrealLifeSpan>(%s)", world(l, false), e), &t_void);
    reach_class(l, l->life_span, writes);
    return made(self_of(l, l->life_span), &t_void);
}

// An Actor's, of `of`: `e` for another's, NULL for this one's
static bool life_span_call(lowering *l, const expr *call, const str n, const char *e, const decl *of, value *v)
{
    if (of->component) return false;
    if (str_eq_c(n, "LifeSpanExpired") && !call->args.count && !e) { // Unreal's own, which ends it
        put_destroy(l, call->at, me(l));
        *v = made("", &t_void);
        return true;
    }
    if (str_eq_c(n, "GetLifeSpan") && !call->args.count) {
        reach(l, N_TIME);
        const char *it = life_span_of(l, of, e, false).s;
        *v = made(text("UnrealLifeSpanLeft(%s, %s, purrTime, %s)", it, timer_now(l), "purrTime.delta"), &t_float);
        return true;
    }
    if (!str_eq_c(n, "SetLifeSpan") || call->args.count != 1) return false;
    l->sets_lives = true;
    reach(l, N_TIME);
    const char *seconds = arg(l, call, 0, &t_float), *it = life_span_of(l, of, e, true).s;
    if (e) put(l, call->at, "%s.Edit<UnrealLifeSpan>(%s, purrLife) { UnrealLast(purrLife, %s, %s, purrTime); }", world(l, true), e, edited(l, "UnrealLifeSpan", e, "purrLife", seconds), timer_now(l));
    else put(l, call->at, "UnrealLast(%s, %s, %s, purrTime);", it, seconds, timer_now(l));
    *v = made("", &t_void);
    return true;
}

// `InitialLifeSpan`, which counts from the start of play: a constructor's or a Blueprint's to set
static bool says_life_span(lowering *l, const loc at, const str n)
{
    if (!str_eq_c(n, "InitialLifeSpan")) return false;
    SAY(l, at, "PUE0007: InitialLifeSpan is counted from when an Actor starts, so simulated code neither sets nor reads it");
    NOTE(l, "set it in the class's constructor or its Blueprint's details. Here, SetLifeSpan(2) says how long it lasts from now, 0 for ever, and GetLifeSpan() how long is left");
    return true;
}

// The classes that override `name`, which Unreal calls, get a system `by` that calls theirs
static void find_own_endings(lowering *l, const char *name, const char *by, const int ends)
{
    static const tok none = {.kind = T_EOF};
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *d = l->prog.decls.items[i];
        const method *own = d->simulated && !d->component ? cpp_method(d, str_from(name)) : NULL;
        bool *const found = ends == ENDS_LIFE ? &d->expires : &d->falls;
        if (!own || *found || (d->parent && method_of(d->parent, str_from(name)))) continue;
        *found = l->grew = true;
        method *calls = NEW(method);
        *calls = (method){.name = str_from(by), .at = own->at, .owner = d, .returns = &t_void, .mark = M_SIMULATE, .mark_at = own->at, .from = &none,
            .parsed = true, .reached = true, .ends = ends};
        cpp_add_method(&l->prog, d, calls);
    }
}

static void find_life_spans(lowering *l)
{
    if (l->lives) find_own_endings(l, "LifeSpanExpired", "purrLifeSpan", ENDS_LIFE);
}

// Nearly every Actor has nothing due in a tick. Such a line, first in a system and of nothing but fields, is tested for
// a whole table's rows before any is taken up
static void put_timers_guard(lowering *l, const method *m)
{
    const char *now = timer_now(l);
    if (m->times) put(l, m->at, "if (%s.soonest - 0.001 > %s) return;", own_timers(l, timers_of(m->owner), false), now);
    else {
        const char *it = life_span_of(l, m->owner, NULL, false).s;
        put(l, m->at, "if (%s.due == 0 || %s.due - 0.001 > %s) return;", it, it, now);
    }
}

static void put_own_ending(lowering *l, const method *m)
{
    if (m->ends == ENDS_LIFE) {
        const char *it = life_span_of(l, m->owner, NULL, true).s;
        put(l, m->at, "%s.due = 0;", it);
        put(l, m->at, "%s.seconds = 0;", it);
    }
    expr f = {.kind = E_NAME, .at = m->at, .name = str_from(m->ends == ENDS_LIFE ? "LifeSpanExpired" : "FellOutOfWorld")}, call = {.kind = E_CALL, .at = m->at, .a = &f};
    lower_expr_stmt(l, &call);
}

// Before every class, as what one's EarlySpawned handler sets is set after it started
static void put_life_spans(lowering *l)
{
    static const char *const lines[] = {
        "// How long an Actor lasts (InitialLifeSpan, SetLifeSpan)",
        "component UnrealLifeSpan",
        "{",
        "    float seconds; // 0 for ever",
        "    int since; // The tick it was set in",
        "    double due; // The tick it ends in, 0 for none",
        "}",
        "",
        "void UnrealLast(mut UnrealLifeSpan life, float seconds, double now, Time time)",
        "{",
        "    life.seconds = seconds;",
        "    life.since = time.tick;",
        "    life.due = seconds > 0 ? now + UnrealTimerTicks(seconds, time.dt) : 0;",
        "}",
        "",
        "// One that spawns at the end of this tick has all of its own left",
        "float UnrealLifeSpanLeft(UnrealLifeSpan life, double now, Time time, float delta) { return life.due > 0 ? float(Math.Max(life.due - now, 0.0)) * time.dt + (life.since == time.tick ? 0.0 : delta) : life.seconds; }",
        "",
    };
    if (!l->lives) return;
    PUT_LINES(l, lines);
    put(l, (loc){0}, "event(EarlySpawned) UnrealLifeSpanStarts(mut UnrealLifeSpan life, Time time)");
    put(l, (loc){0}, "{");
    put(l, (loc){0}, "    if (life.due == 0) UnrealLast(life, life.seconds, time.ticks, time);");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}

// The Actors a system that ends them all leaves to their own classes' systems
static const char *without_own(const lowering *l, const int ends)
{
    sb but = {0};
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (ends == ENDS_LIFE ? d->expires : d->falls) sb_printf(&but, ", without " STR_FMT, STR_ARG(d->name));
    }
    return but.len ? but.data : "";
}

// ...and its line, as put_destroy. It has a `mut World world` where what's attached to it is let stand
static void put_end_where(lowering *l, const char *when)
{
    if (!l->attaches || !l->level_parents) {
        put(l, (loc){0}, "    if (%s) %s;", when, l->attaches ? "this.DestroyAlone<ASimulatedActor>()" : "this.Destroy()");
        return;
    }
    put(l, (loc){0}, "    if (!(%s)) return;", when);
    put(l, (loc){0}, "    PlainParents.LetStand(world, this, world.LocalToWorld(this).c3.xyz, UnrealTurnOf(world, this, world.Get<Transform>(this)), UnrealScaleIn(world, this));");
    put(l, (loc){0}, "    this.DestroyAlone<ASimulatedActor>();");
}

static void put_life_spans_end(lowering *l)
{
    if (!l->lives) return;
    if (l->sets_lives) put_timers_order(l); // One set again in the tick it would end in lasts
    put(l, (loc){0}, "system UnrealLifeSpans(UnrealLifeSpan life, Time time%s%s)", l->attaches && l->level_parents ? ", mut World world" : "", without_own(l, ENDS_LIFE));
    put(l, (loc){0}, "{");
    put_end_where(l, "life.due > 0 && life.due <= time.ticks + 0.001");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}
