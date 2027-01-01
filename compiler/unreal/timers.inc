// GetWorldTimerManager().SetTimer(Reloading, this, &AGun::Reloaded, 1.5f): timers of the match's, by Unreal's own names.
// An Actor's are in the component of the first of its classes (UnrealTimers), each with the tick
// it's due in, so one that waits is only looked at. Each class with a method a timer calls has a system after the tick's
// others, `<Class>_purrTimers`, that calls what's due: a method of the class's with no body of its own (put_timers_body).
// A class has its parents' too, for its own versions of what theirs call, so each has a name by how many parents it has
// (timers_name).
// Included by lower.c, above match_call.
//
// An FTimerHandle says which Actor its timer is on. Most only ever name one of the Actor's that has them, which is found in
// its own list. One given another Actor's or part's timer, or written to otherwise, may name any (`names_any`): it's looked
// for in the World, by the methods that do and no others, as a system that asks the World runs beside fewer.

static void lower_expr_stmt(lowering *l, const expr *e);
static const decl *scope_class(const lowering *l, str scope);

// `GetWorldTimerManager()` or `GetWorld()->GetTimerManager()`, of whatever Actor: there's one a world
static bool is_timers(const expr *e)
{
    if (e->kind != E_CALL || e->args.count || (e->a->kind != E_NAME && e->a->kind != E_MEMBER)) return false;
    if (str_eq_c(e->a->name, "GetWorldTimerManager")) return true;
    const expr *world = e->a->a;
    return e->a->kind == E_MEMBER && str_eq_c(e->a->name, "GetTimerManager") && world->kind == E_CALL && !world->args.count
        && (world->a->kind == E_NAME || world->a->kind == E_MEMBER) && str_eq_c(world->a->name, "GetWorld");
}

// The first class of the project's that `d` derives from, whose component has the Actor's timers, or the part's
static decl *timers_of(const decl *d)
{
    while (d->parent && d->parent->parent) d = d->parent;
    return (decl *)(uintptr_t)d;
}

static str timers_name(const decl *d)
{
    int classes = 1;
    for (; d->parent && d->parent->parent; d = d->parent) classes++;
    return str_from(classes == 1 ? "purrTimers" : text("purrTimers%d", classes));
}

static const field *handle_in(lowering *l, const field *f)
{
    if (f->type->kind != K_TIMER) return NULL;
    l->grew |= !f->timed;
    ((field *)(uintptr_t)f)->timed = true;
    return f;
}

static void names_any(lowering *l, const value v)
{
    bool *any = v.handle ? &((field *)(uintptr_t)v.handle)->any_timer : NULL;
    if (v.local && l->m) {
        while (l->m->any_timer.count <= v.local->slot) vec_push(l->m->any_timer, false);
        any = &l->m->any_timer.items[v.local->slot];
    }
    if (!any || *any) return;
    *any = l->grew = true;
}

// Whether a handle only names timers in the list of its own entity's that `timers_of(handle_class())` has
static bool names_own(const lowering *l, const value v)
{
    if (v.handle) return !v.handle->any_timer;
    if (!v.local || !v.local->bare || v.local->type->kind != K_TIMER) return false;
    return v.local->slot >= l->m->any_timer.count || !l->m->any_timer.items[v.local->slot];
}

static const decl *handle_class(const lowering *l, const value v)
{
    return timers_of(v.handle ? v.of : l->m->owner);
}

// Whether a handle's value is of a timer in this entity's list that `first` has, or of none
static bool keeps_own(const lowering *l, const value from, const decl *first)
{
    return strcmp(from.s, "default") == 0 || (names_own(l, from) && !from.entity && handle_class(l, from) == first);
}

// A handle written to, that names what it did or nothing
static void put_handle(lowering *l, const loc at, const value v, const char *after)
{
    l->keeps_timer = true;
    put_change(l, at, v, "", after);
    l->keeps_timer = false;
}

// Which tick it is, as UnrealTimer.due counts them
static const char *timer_now(lowering *l)
{
    reach(l, N_TIME);
    return "purrTime.ticks";
}

// `m`, as what a timer calls: its number among its class's, which has a system for them from here on
static int timed(lowering *l, method *m)
{
    decl *d = m->owner, *first = timers_of(d);
    if (!first->times) {
        first->times = ++l->timer_roots;
        l->grew = true;
    }
    for (int i = 0; i < d->timed.count; i++)
        if (d->timed.items[i] == m) return i;
    if (!d->timed.count) {
        static const tok none = {.kind = T_EOF};
        method *calls = NEW(method);
        *calls = (method){.name = timers_name(d), .at = m->at, .owner = d, .returns = &t_void, .mark = M_SIMULATE, .mark_at = m->at, .from = &none,
            .parsed = true, .reached = true, .times = ++l->timer_classes};
        cpp_add_method(&l->prog, d, calls);
    }
    vec_push(d->timed, m);
    l->grew = true;
    return d->timed.count - 1;
}

static int times_of(const decl *d)
{
    for (int i = 0; i < d->methods.count; i++)
        if (d->methods.items[i]->times) return d->methods.items[i]->times;
    return 0;
}

// `&AGun::Reloaded`, with the object it's called on: the method, NULL once said
static method *timer_method(lowering *l, const expr *e, const decl *of)
{
    if (e->kind != E_UNARY || !op(e, "&") || e->a->kind != E_SCOPE) {
        SAY(l, e->at, "PUE0019: a timer calls one of " STR_FMT "'s methods, as &" STR_FMT "::Reloaded", STR_ARG(of->name), STR_ARG(of->name));
        return NULL;
    }
    const decl *d = scope_class(l, e->a->scope);
    const str n = e->a->name;
    method *m = d && is_a(of, d) ? method_of(d, n) : NULL;
    if (!m && d && d->simulated && method_of(d, n)) {
        SAY(l, e->at, "PUE0019: " STR_FMT "::" STR_FMT " is a method of " STR_FMT "'s, and this timer is given " STR_FMT, STR_ARG(e->a->scope), STR_ARG(n), STR_ARG(d->name), STR_ARG(of->name));
        NOTE(l, "give it an " STR_FMT " to call it on: SetTimer(Handle, Other, &" STR_FMT "::" STR_FMT ", 1.5f)", STR_ARG(d->name), STR_ARG(d->name), STR_ARG(n));
        return NULL;
    }
    if (!m) {
        SAY(l, e->at, "PUE0019: " STR_FMT " has no method " STR_FMT "::" STR_FMT " for a timer", STR_ARG(of->name), STR_ARG(e->a->scope), STR_ARG(n));
        suggestion near = suggest_start(n);
        for (const decl *c = of; c; c = c->parent)
            for (int i = 0; i < c->methods.count; i++) suggest_consider(&near, c->methods.items[i]->name);
        if (l->said) suggest_note(&near);
        return NULL;
    }
    if (m->params.count || m->is_static || m->returns->kind != K_VOID) {
        SAY(l, e->at, "PUE0019: " STR_FMT "::" STR_FMT " %s, and a timer calls a void method of the object's that takes nothing", STR_ARG(m->owner->name), STR_ARG(n),
            m->is_static ? "is static" : m->params.count ? "takes parameters" : waits(m) ? "waits" : "returns a value");
        if (m->params.count) NOTE(l, "keep what it needs in a UPROPERTY, or start a method that waits, which is given it: FMatchTask Later(int32 By) { co_await Match::Wait(2); " STR_FMT "(By); }", STR_ARG(n));
        else NOTE(l, "give it a method that calls this one: void " STR_FMT "Due() { " STR_FMT "(); }", STR_ARG(n), STR_ARG(n));
        return NULL;
    }
    return m;
}

// The FTimerHandle a call is given, as a place where `sets`: false once said
static bool timer_handle(lowering *l, const expr *call, const bool sets, value *v)
{
    const expr *e = call->args.items[0];
    const bool had = l->captures;
    l->captures = true; // It's read, then written
    *v = lower_expr(l, e);
    l->captures = had;
    if (v->type->kind == K_BAD) return false;
    if (v->type->kind != K_TIMER || (sets && !v->place)) {
        SAY(l, e->at, "PUE0019: this is given an FTimerHandle%s", sets ? " that it sets" : "");
        NOTE(l, "keep one beside the Actor's fields: UPROPERTY() FTimerHandle Reloading;");
        return false;
    }
    return true;
}

// This entity's list where its timers are: "self.purrTimers"
static char *own_timers(lowering *l, const decl *first, const bool sets)
{
    reach_class(l, first, sets);
    if (sets) reach_class(l, first, false);
    return text("%s.purrTimers", self_of(l, first));
}

// Destroy(): an Actor is there until its tick ends, and what it had still to do in it isn't done
static void end_timers(lowering *l, const loc at)
{
    if (l->m->owner->simulated && timers_of(l->m->owner)->times) put(l, at, "%s.ClearAll();", own_timers(l, timers_of(l->m->owner), true));
}

// Whether the handle can name any timer. Where it can't, the call does nothing, which is said
static bool any_timers(lowering *l, const expr *call, const value handle, const str n)
{
    const bool own = names_own(l, handle);
    if (own ? handle_class(l, handle)->times : l->timer_roots) return true;
    const str of = own ? handle_class(l, handle)->name : l->m->owner->name;
    SAY(l, call->at, "PUE0019: nothing sets a timer of " STR_FMT "'s, so " STR_FMT " does nothing here", STR_ARG(of), STR_ARG(n));
    NOTE(l, "set one with GetWorldTimerManager().SetTimer(Handle, this, &" STR_FMT "::Reloaded, 1.5f)", STR_ARG(of));
    return false;
}

// The timer a handle names, as an UnrealTimer to read. `handle`: `v`, or a copy of it
static const char *timer_named(lowering *l, const value v, const char *handle)
{
    const decl *first = names_own(l, v) ? handle_class(l, v) : timers_of(l->m->owner);
    if (names_own(l, v) && v.entity) return text("%s.Get<" STR_FMT ">(%s).purrTimers.Of(%s.id)", world(l, false), STR_ARG(first->name), v.entity, handle);
    if (names_own(l, v)) return text("%s.Of(%s.id)", own_timers(l, first, false), handle);
    l->grew |= !l->any_timer;
    l->any_timer = true;
    if (!first->times) return text("UnrealTimerOf(%s, %s)", world(l, false), handle);
    return text("(%s.on == %s && %s.list == %d ? %s.Of(%s.id) : UnrealTimerOf(%s, %s))", handle, me(l), handle, first->times, own_timers(l, first, false), handle, world(l, false), handle);
}

// A line for the timers of another's: `into`, "Handle = " or nothing, then what's called of its list
static void put_timers_of(lowering *l, const loc at, const decl *first, const char *entity, const char *into, const char *does)
{
    const char *c = str_to_cstr(first->name);
    put(l, at, "if (%s.Has<%s>(%s)) %s.Edit<%s>(%s, purrTimed) { %spurrTimed.purrTimers.%s; }", world(l, false), c, entity, world(l, true), c, entity, into, edited(l, c, entity, "purrTimed", does));
}

// A line for the timer a handle names: `does` is what's called of its list, "Clear(%s.id)"
static void put_timer_named(lowering *l, const loc at, const value v, const char *handle, const char *does)
{
    const decl *first = names_own(l, v) ? handle_class(l, v) : timers_of(l->m->owner);
    if (names_own(l, v) && v.entity) put_timers_of(l, at, first, v.entity, "", does);
    else if (names_own(l, v)) put(l, at, "%s.%s;", own_timers(l, first, true), does);
    else if (first->times) put(l, at, "if (%s.on == %s && %s.list == %d) %s.%s;", handle, me(l), handle, first->times, own_timers(l, first, true), does);
    if (names_own(l, v)) return;
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (!d->times) continue;
        const char *not_own = d == first ? text("%s.on != %s && ", handle, me(l)) : "";
        put(l, at, "if (%s%s.list == %d && %s.Has<%s>(%s.on)) %s.Edit<%s>(%s.on, purrTimed) { purrTimed.purrTimers.%s; }", not_own, handle, d->times,
            world(l, false), part_name(d), handle, world(l, true), part_name(d), handle, does);
    }
}

// SetTimer(Handle, this, &AGun::Reloaded, Rate, bLoop, FirstDelay), and SetTimerForNextTick(this, &AGun::Reloaded)
static value set_timer(lowering *l, const expr *call, const bool next)
{
    const expr *const *args = (const expr *const *)call->args.items;
    int count = call->args.count, object = next ? 0 : 1;
    // An FTimerDelegate made here is its object and its method
    const expr *made_of = count > object && args[object]->kind == E_CALL && args[object]->a->kind == E_SCOPE && str_eq_c(args[object]->a->scope, "FTimerDelegate") ? args[object] : NULL;
    if (made_of && !str_eq_c(made_of->a->name, "CreateUObject") && !str_eq_c(made_of->a->name, "CreateWeakLambda") && !str_eq_c(made_of->a->name, "CreateLambda")) made_of = NULL;
    if (count > object && args[object]->kind == E_LAMBDA) {
        SAY(l, args[object]->at, "PUE0019: a timer of the match's calls a method, and not a lambda");
        NOTE(l, "write what it does as a method, void Reloaded(), and give it that: SetTimer%s(%sthis, &" STR_FMT "::Reloaded%s)", next ? "ForNextTick" : "", next ? "" : "Handle, ",
            STR_ARG(l->m->owner->name), next ? "" : ", 1.5f");
        return lost(l);
    }
    const int rate = object + (made_of ? 1 : 2);
    if (made_of && (made_of->args.count != 2 || !str_eq_c(made_of->a->name, "CreateUObject"))) {
        SAY(l, made_of->at, "PUE0019: a timer of the match's calls a method that takes nothing");
        NOTE(l, "write SetTimer(Handle, this, &" STR_FMT "::Reloaded, 1.5f), and keep what the method needs in a UPROPERTY. To hand it values, start a method that waits: "
            "FMatchTask Later(int32 By) { co_await Match::Wait(1.5f); ... }", STR_ARG(l->m->owner->name));
        return lost(l);
    }
    if (count < rate + !next || count > (next ? rate : rate + 3)) {
        SAY(l, call->at, next ? "PUE0019: SetTimerForNextTick takes the object and its method" : "PUE0019: SetTimer takes a handle, the object, its method, the seconds, then whether it loops and the first wait");
        NOTE(l, next ? "write SetTimerForNextTick(this, &" STR_FMT "::Reloaded)" : "write SetTimer(Handle, this, &" STR_FMT "::Reloaded, 1.5f), or SetTimer(Handle, this, &" STR_FMT "::Beep, 0.5f, true)",
            STR_ARG(l->m->owner->name), STR_ARG(l->m->owner->name));
        return lost(l);
    }
    value handle = {0};
    if (!next && !timer_handle(l, call, true, &handle)) return lost(l);
    const expr *who = made_of ? made_of->args.items[0] : args[object], *what = made_of ? made_of->args.items[1] : args[object + 1];
    value on = lower_expr(l, who);
    if (on.type->kind == K_BAD) return lost(l);
    if (on.type->kind != K_OBJECT || !on.type->of || !on.type->of->simulated) {
        SAY(l, who->at, "PUE0019: a timer of the match's calls a method of a simulated object: this, one of its components, or another Actor");
        return lost(l);
    }
    method *m = timer_method(l, what, on.type->of);
    if (!m) return lost(l);
    const int which = timed(l, m);
    const decl *first = timers_of(m->owner);
    const bool own = who->kind == E_THIS || on.own;
    if (!own) on.s = (char *)(uintptr_t)named_once(l, on, who->at);
    if (!next && names_own(l, handle) && (first != handle_class(l, handle) || (own ? handle.entity != NULL : !handle.entity || strcmp(handle.entity, on.s) != 0))) names_any(l, handle);
    const char *entity = own ? me(l) : on.s;
    const char *had = "0";
    if (!next && !names_own(l, handle)) put_timer_named(l, call->at, handle, handle.s, text("Clear(%s.id)", handle.s));
    else if (!next) had = text("%s.id", handle.s);
    const char *seconds = next ? "0.0" : arg(l, call, rate, &t_float), *loops = "false", *wait = "-1.0", *once = "false";
    decl *const all = cpp_find(&l->prog, str_from("FTimerManagerTimerParameters"));
    const type whole = {.kind = K_STRUCT, .of = all, .name = all->name};
    const expr *more = !next && count == rate + 2 ? args[rate + 1] : NULL; // Whether it loops, or the three in one
    const value how = !more ? (value){0} : lower_for(l, more, more->kind == E_MAKE && !more->type ? &whole : &t_bool);
    if (more && how.type->kind == K_BAD) return lost(l);
    if (more && how.type->kind == K_STRUCT && how.type->of == all) {
        const char *it = how.s;
        if (!how.simple) {
            it = text("purrTimer%d", ++l->made);
            put(l, more->at, "%s %s = %s;", type_name(l, how.type, more->at), it, how.s);
        }
        loops = text("%s.bLoop", it);
        wait = text("%s.FirstDelay", it);
        once = text("%s.bMaxOncePerFrame", it);
    } else if (more) loops = as(l, how, &t_bool, more->at);
    else if (!next && count == rate + 3) {
        loops = arg(l, call, rate + 1, &t_bool);
        wait = arg(l, call, rate + 2, &t_float);
    }
    if (!own) { // The line that sets it is only for an Actor that's there
        seconds = asked_again(l, seconds, &t_float, call->at);
        loops = asked_again(l, loops, &t_bool, call->at);
        wait = asked_again(l, wait, &t_float, call->at);
    }
    reach(l, N_TIME);
    char *const set = text("Set%s(%s%s, %d, %d, %d, %s, %s)", next ? "Next" : "", next ? "" : text("%s, ", had), entity, first->times, times_of(m->owner), which, timer_now(l),
        next ? "purrTime" : text("purrTime, %s, %s, %s, %s", seconds, loops, wait, once));
    char *given = own ? text("%s.%s", own_timers(l, first, true), set) : NULL;
    if (!own) { // Its handle is kept, then written, as the Actor may be the one whose field it is
        given = text("purrTimer%d", ++l->made);
        put(l, call->at, "mut UnrealTimerHandle %s = default;", given);
        put_timers_of(l, call->at, first, entity, text("%s = ", given), set);
    }
    if (!next) {
        put_handle(l, call->at, handle, text(" = %s", given));
        return made("", &t_void);
    }
    if (l->line == call && !own) return made("", &t_void);
    if (l->line == call) return made(given, &t_void);
    if (!own) return made(given, &t_timer);
    const char *kept = text("purrTimer%d", ++l->made); // The line that reads it may read the timers too
    put(l, call->at, "UnrealTimerHandle %s = %s;", kept, given);
    return made((char *)(uintptr_t)kept, &t_timer);
}

// ClearAllTimersForObject(this), or for another
static value clear_timers(lowering *l, const expr *call)
{
    if (!takes(l, call, 1, 1)) return lost(l);
    const expr *who = call->args.items[0];
    value on = lower_expr(l, who);
    if (on.type->kind == K_BAD) return lost(l);
    if (on.type->kind != K_OBJECT || !on.type->of || !on.type->of->simulated) {
        SAY(l, who->at, "PUE0019: ClearAllTimersForObject takes a simulated object: this, one of its components, or another Actor");
        return lost(l);
    }
    const decl *first = timers_of(on.type->of);
    if (!first->times) {
        SAY(l, call->at, "PUE0019: nothing sets a timer of " STR_FMT "'s, so there's none to clear", STR_ARG(on.type->of->name));
        return l->said ? lost(l) : made("", &t_void);
    }
    if (who->kind == E_THIS || on.own) return made(text("%s.ClearAll()", own_timers(l, first, true)), &t_void);
    on.s = (char *)(uintptr_t)named_once(l, on, who->at);
    put_timers_of(l, call->at, first, on.s, "", "ClearAll()");
    return made("", &t_void);
}

// What the timer manager is asked: `n` of `call`
static value timer_call(lowering *l, const expr *call, const str n)
{
    static const struct {
        const char *name, *purr;
        const type *gives; // NULL for one that changes the timer
    } calls[] = {
        {"IsTimerActive", "IsActive", &t_bool}, {"IsTimerPaused", "IsPaused", &t_bool}, {"TimerExists", "Exists", &t_bool}, {"GetTimerRemaining", "Left", &t_float},
        {"GetTimerElapsed", "Went", &t_float}, {"GetTimerRate", "Rate", &t_float}, {"ClearTimer", "Clear", NULL}, {"PauseTimer", "Pause", NULL}, {"UnPauseTimer", "GoOn", NULL},
    };
    if (!l->m || l->m->is_static) {
        SAY(l, call->at, "PUE0019: a timer is an Actor's, and %s", l->m ? text(STR_FMT " is static", STR_ARG(l->m->name)) : "this is no method of one's");
        return lost(l);
    }
    if (str_eq_c(n, "SetTimer")) return set_timer(l, call, false);
    if (str_eq_c(n, "SetTimerForNextTick")) return set_timer(l, call, true);
    if (str_eq_c(n, "ClearAllTimersForObject")) return clear_timers(l, call);
    size_t i = 0;
    while (i < sizeof calls / sizeof *calls && !str_eq_c(n, calls[i].name)) i++;
    if (i == sizeof calls / sizeof *calls) {
        SAY(l, call->at, "PUE0019: the match's timers have no " STR_FMT, STR_ARG(n));
        NOTE(l, "they have SetTimer, SetTimerForNextTick, ClearTimer, ClearAllTimersForObject, PauseTimer, UnPauseTimer, IsTimerActive, IsTimerPaused, TimerExists, GetTimerRemaining, "
            "GetTimerElapsed and GetTimerRate");
        return lost(l);
    }
    if (!takes(l, call, 1, 1)) return lost(l);
    const type *gives = calls[i].gives;
    value handle;
    const bool clears = str_eq_c(n, "ClearTimer");
    if (!timer_handle(l, call, clears, &handle)) return lost(l);
    if (!any_timers(l, call, handle, n)) return l->said ? lost(l) : made(gives == &t_bool ? "false" : gives ? "0.0" : "", gives ? gives : &t_void);
    const char *it = handle.s;
    if (!handle.simple && !names_own(l, handle)) { // It's asked more than once
        it = text("purrTimer%d", ++l->made);
        put(l, call->at, "UnrealTimerHandle %s = %s;", it, handle.s);
    }
    if (gives) return made(text("%s.%s(%s)", timer_named(l, handle, it), calls[i].purr, gives == &t_bool || str_eq_c(n, "GetTimerRate") ? "" : (reach(l, N_TIME), text("%s, purrTime, %s", timer_now(l), "purrTime.delta"))), gives);
    put_timer_named(l, call->at, handle, it, text("%s(%s.id%s)", calls[i].purr, it, clears ? "" : text(", %s, purrTime%s", timer_now(l), str_eq_c(n, "PauseTimer") ? text(", %s", "purrTime.delta") : "")));
    if (clears) put_handle(l, call->at, handle, " = default");
    return made("", &t_void);
}

// Handle.IsValid() and Handle.Invalidate()
static value handle_call(lowering *l, const expr *call, const value on, const str n)
{
    if (str_eq_c(n, "IsValid") && takes(l, call, 0, 0)) return (value){.s = text("%s.id != 0", wrap(on)), .type = &t_bool, .compound = true};
    if (str_eq_c(n, "Invalidate") && takes(l, call, 0, 0)) {
        put_handle(l, call->at, on, " = default");
        return made("", &t_void);
    }
    SAY(l, call->at, "PUE0019: an FTimerHandle has no " STR_FMT, STR_ARG(n));
    NOTE(l, "it has IsValid and Invalidate. The timer it names is asked for by GetWorldTimerManager(), as GetWorldTimerManager().GetTimerRemaining(Handle)");
    return lost(l);
}

// The body of a class's system: each method that's due, the longest due first
static void put_timers_body(lowering *l, const method *m)
{
    const decl *d = m->owner;
    const char *all = own_timers(l, timers_of(d), true);
    put(l, m->at, "while (%s.Due(%d, %s, out var purrDue))", all, m->times, timer_now(l));
    put(l, (loc){0}, "{");
    l->depth++;
    put(l, (loc){0}, "switch (purrDue)");
    put(l, (loc){0}, "{");
    l->depth++;
    for (int i = 0; i < d->timed.count; i++) {
        put(l, d->timed.items[i]->at, "case %d:", i);
        l->depth++;
        expr f = {.kind = E_NAME, .at = d->timed.items[i]->at, .name = d->timed.items[i]->name}, call = {.kind = E_CALL, .at = f.at, .a = &f};
        lower_expr_stmt(l, &call);
        put(l, (loc){0}, "break;");
        l->depth--;
    }
    l->depth--;
    put(l, (loc){0}, "}");
    l->depth--;
    put(l, (loc){0}, "}");
}

// Timers are called when the tick's methods and its physics step are done, as Unreal's are. The methods are a stage,
// where each class's timers once named every one of them: half of the text of a game of many classes
static void put_timers_order(lowering *l)
{
    if (!l->after_ticks) l->after_ticks = l->grew = true;
    if (l->ticks) put(l, (loc){0}, "[After(UnrealStages.Ticks)]");
    if (l->physics) put(l, (loc){0}, "[After(Box3D.PhysicsStages.Step)]");
}

static void put_ticks_stage(lowering *l)
{
    if (!l->after_ticks || !l->ticks) return;
    put(l, (loc){0}, "// The simulated methods of a tick, which timers and life spans wait for");
    put(l, (loc){0}, "enum UnrealStages { Ticks }");
    put(l, (loc){0}, "");
}

static void put_timers(lowering *l)
{
    static const char *const ticks[] = {
        "// Seconds as ticks, a whole number of them where it's that but for how a float holds it",
        "double UnrealTimerTicks(float seconds, float dt)",
        "{",
        "    double ticks = double(seconds) / double(dt);",
        "    double whole = Math.Floor(ticks + 0.5);",
        "    return Math.Max(Math.Abs(ticks - whole) < 0.001 + ticks * 0.000001 ? whole : ticks, 0.01);",
        "}",
        "",
    };
    static const char *const lines[] = {
        "// A timer of an Actor's (GetWorldTimerManager()), and the FTimerHandle that names it",
        "struct UnrealTimer",
        "{",
        "    int id; // 0 for none",
        "    int of; // The class whose method it calls, and which of those",
        "    int method;",
        "    double due; // The tick it's due in, or how many are left where it's paused",
        "    double every; // Ticks between its calls, where it loops",
        "    float rate;",
        "    bool loops;",
        "    bool once; // ...and is called once a tick at most",
        "    bool paused;",
        "    bool runs; // Its method is being called",
        "    bool late; // This tick's timers are being called, so the tick is counted (UnrealTimers.Of)",
        "    int since; // The tick it was set in or went on in, which isn't",
        "",
        "    bool Exists() { return id != 0; }",
        "    bool IsActive() { return id != 0 && !paused; }",
        "    bool IsPaused() { return id != 0 && paused; }",
        "    float Rate() { return id != 0 ? rate : -1.0; }",
        "    // As Unreal's have it: a tick's time is counted when its timers are called, after what the tick's methods ask",
        "    double Waits(double now, Time time, float delta) { return paused ? due : due - now + (late || since == time.tick ? 0.0 : double(delta) / double(time.dt)); }",
        "    float Left(double now, Time time, float delta) { return id != 0 ? float(runs ? 0.0 : Math.Max(Waits(now, time, delta), 0.0)) * time.dt : -1.0; }",
        "    float Went(double now, Time time, float delta) { return id != 0 ? rate - float(Waits(now, time, delta)) * time.dt : -1.0; }",
        "}",
        "",
        "struct UnrealTimerHandle",
        "{",
        "    Entity on;",
        "    int list; // Which class's component has it",
        "    int id;",
        "}",
        "",
        "struct UnrealTimers",
        "{",
        "    int last;",
        "    bool calls; // One of a class's is being called",
        "    double soonest; // The tick before which none of them is due, so most ticks look no further",
        "    List<UnrealTimer> all;",
        "",
        "    mut UnrealTimerHandle Set(int had, Entity on, int list, int of, int method, double now, Time time, float rate, bool loops, float first, bool once)",
        "    {",
        "        Clear(had);",
        "        if (!(rate > 0)) return default;",
        "        last++;",
        "        double every = UnrealTimerTicks(rate, time.dt);",
        "        double due = now + (first >= 0 ? UnrealTimerTicks(first, time.dt) : every);",
        "        soonest = Math.Min(soonest, due);",
        "        all.Add(UnrealTimer { id = last, of = of, method = method, due = due, every = every, rate = rate, loops = loops, once = once, since = time.tick });",
        "        return UnrealTimerHandle { on = on, list = list, id = last };",
        "    }",
        "",
        "    mut UnrealTimerHandle SetNext(Entity on, int list, int of, int method, double now, Time time)",
        "    {",
        "        last++;",
        "        soonest = Math.Min(soonest, now + 0.01);",
        "        all.Add(UnrealTimer { id = last, of = of, method = method, due = now + 0.01, every = 0.01, since = time.tick });",
        "        return UnrealTimerHandle { on = on, list = list, id = last };",
        "    }",
        "",
        "    int IndexOf(int id)",
        "    {",
        "        for (var i = 0; i < all.count; i++)",
        "            if (all[i].id == id) return i;",
        "        return -1;",
        "    }",
        "",
        "    UnrealTimer Of(int id)",
        "    {",
        "        var i = IndexOf(id);",
        "        if (i < 0) return default;",
        "        mut UnrealTimer it = all[i];",
        "        it.late = calls;",
        "        return it;",
        "    }",
        "",
        "    mut void Clear(int id)",
        "    {",
        "        var i = IndexOf(id);",
        "        if (i >= 0) all.RemoveAt(i);",
        "    }",
        "",
        "    mut void ClearAll() { all.Clear(); }",
        "",
        "    mut void Pause(int id, double now, Time time, float delta)",
        "    {",
        "        var i = IndexOf(id);",
        "        if (i < 0 || all[i].paused) return;",
        "        if (all[i].runs && !all[i].loops) { all.RemoveAt(i); return; } // It has nothing left to wait for",
        "        all[i].due = Of(id).Waits(now, time, delta);",
        "        all[i].paused = true;",
        "        all[i].runs = false;",
        "    }",
        "",
        "    mut void GoOn(int id, double now, Time time)",
        "    {",
        "        var i = IndexOf(id);",
        "        if (i < 0 || !all[i].paused) return;",
        "        all[i].paused = false;",
        "        all[i].due = now + Math.Max(all[i].due, 0.01);",
        "        all[i].since = time.tick;",
        "        soonest = Math.Min(soonest, all[i].due);",
        "    }",
        "",
        "    // The one that ran is gone, or waits again where it loops: once more now where it's due by then too. Then it's the",
        "    // longest due of a class's timers. False for none",
        "    mut bool Due(int of, double now, out int method)",
        "    {",
        "        method = -1;",
        "        calls = false;",
        "        mut int next = -1;",
        "        for (var i = 0; i < all.count; i++)",
        "            if (all[i].runs) next = i;",
        "        if (next >= 0 && !all[next].loops) { all.RemoveAt(next); next = -1; }",
        "        if (next >= 0)",
        "        {",
        "            all[next].due += all[next].every;",
        "            all[next].runs = false;",
        "            if (all[next].once) all[next].due += all[next].every * Math.Max(Math.Floor((now + 0.001 - all[next].due) / all[next].every) + 1, 0.0);",
        "            if (all[next].due > now + 0.001) next = -1;",
        "        }",
        "        if (next < 0)",
        "        {",
        "            for (var i = 0; i < all.count; i++)",
        "                if (all[i].of == of && !all[i].paused && all[i].due <= now + 0.001 && (next < 0 || all[i].due < all[next].due)) next = i;",
        "        }",
        "        if (next < 0)",
        "        {",
        "            soonest = 1e300;",
        "            for (var i = 0; i < all.count; i++)",
        "                if (!all[i].paused) soonest = Math.Min(soonest, all[i].due);",
        "            return false;",
        "        }",
        "        method = all[next].method;",
        "        all[next].runs = true;",
        "        calls = true;",
        "        return true;",
        "    }",
        "}",
        "",
    };
    const bool timers = l->timer_roots || l->holds_timers;
    if (timers || l->lives) PUT_LINES(l, ticks);
    if (timers) PUT_LINES(l, lines);
    if (!l->any_timer) return;
    put(l, (loc){0}, "UnrealTimer UnrealTimerOf(World world, UnrealTimerHandle handle)");
    put(l, (loc){0}, "{");
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (d->times) put(l, (loc){0}, "    if (handle.list == %d && world.Has<%s>(handle.on)) return world.Get<%s>(handle.on).purrTimers.Of(handle.id);", d->times, part_name(d), part_name(d));
    }
    put(l, (loc){0}, "    return default;");
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}
