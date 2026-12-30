// ON_CHANGED(Hp): a method that runs when a UPROPERTY of its class changed, after everything that ran in the tick. The
// match's is Purr's event(Changed<AHero.Hp>); one marked Local is Unreal's own to run, and the Purr has a tap for it, so
// the match gives the plugin the change (PurrMirror.cpp's Hear). It takes the value it had, as Unreal's OnRep_Hp(int32
// OldHp) does, or that and what it is now.

static bool same_type(const type *a, const type *b)
{
    if (a->kind != b->kind || a->of != b->of) return false;
    return (!a->item || !b->item || same_type(a->item, b->item)) && (!a->key || !b->key || same_type(a->key, b->key));
}

static bool holds_task(const type *t)
{
    if (t->kind == K_TASK || t->kind == K_TIMER) return true;
    for (int i = 0; t->kind == K_STRUCT && i < t->of->fields.count; i++)
        if (!t->of->fields.items[i].constant && holds_task(t->of->fields.items[i].type)) return true;
    return false;
}

// What `m` watches, and the class that has it. NULL for what can't be watched, said
static const field *watched(lowering *l, const method *m, const decl **of)
{
    const str c = m->owner->name, n = m->event;
    const field *f = field_of(m->owner, n, of);
    if (!f) {
        for (const decl *d = m->owner; d; d = d->parent)
            for (int i = 0; i < d->plain.count; i++) {
                if (!str_eq(d->plain.items[i].name, n)) continue;
                SAY(l, m->mark_at, "PUE0014: " STR_FMT " is this machine's own, so the match doesn't say when it changes", STR_ARG(n));
                NOTE(l, "write UPROPERTY() before it to put it in the match");
                return NULL;
            }
        SAY(l, m->mark_at, "PUE0014: " STR_FMT " has no field '" STR_FMT "' to watch", STR_ARG(c), STR_ARG(n));
        NOTE(l, "ON_CHANGED takes the name of a UPROPERTY of the class, or of one it derives from: ON_CHANGED(Hp)");
        return NULL;
    }
    if (f->constant) {
        SAY(l, m->mark_at, "PUE0014: " STR_FMT " is constexpr, so it never changes", STR_ARG(n));
        NOTE(l, "make it a UPROPERTY() if the match changes it");
        return NULL;
    }
    if (holds_plain(f->type) || holds_area(f->type) || of_avoidance(l, f)) asks(l, f);
    const bool collides = holds_placed(f->type), holds = holds_constraint(f->type) || collides;
    if (is_part(f) || holds || f->type->kind == K_BODY || f->type->kind == K_ANIMATOR) {
        SAY(l, m->mark_at, "PUE0014: " STR_FMT " is a component of the Actor's, and stays the same one", STR_ARG(n));
        if (is_part(f) && f->type->of->shared) NOTE(l, "watch a field of it in a class of yours that derives from " STR_FMT ", and give the Actor that one", STR_ARG(f->type->of->name));
        else if (is_part(f)) NOTE(l, "watch a field of it, in the component's own class: ON_CHANGED(Current) in " STR_FMT, STR_ARG(f->type->of->name));
        else NOTE(l, "read the %s in a SIMULATE method, and keep what you compare in a UPROPERTY", collides ? "component" : holds ? "constraint" : f->type->kind == K_BODY ? "body" : "animator");
        return NULL;
    }
    type_name(l, f->type, f->at); // A struct's fields are read before they're looked through
    if (holds_more(f->type) || holds_task(f->type)) {
        SAY(l, m->mark_at, "PUE0014: " STR_FMT "'s type is " STR_FMT ", and ON_CHANGED watches what has no text, container or FMatchTask in it", STR_ARG(n), STR_ARG(f->type->name));
        NOTE(l, "watch a number that changes with it: UPROPERTY() int32 " STR_FMT "Changes = 0; and " STR_FMT "Changes++; where it changes", STR_ARG(n), STR_ARG(n));
        return NULL;
    }
    return f;
}

// Whether `takes` are what a method that watches `f` may take: nothing, what it was, or that and what it is
static bool takes_change(const lowering *l, const method *m, const field *f, const params *takes)
{
    const char *type = str_to_cstr(f->type->name);
    const bool big = f->type->kind == K_STRUCT || f->type->kind == K_VEC3 || f->type->kind == K_TURN || f->type->kind == K_QUAT || f->type->kind == K_VEC4 || f->type->kind == K_INT3;
    const char *one = big ? text("const %s& ", type) : text("%s ", type);
    if (takes->count > 2) {
        SAY(l, takes->items[2]->at, "PUE0014: ON_CHANGED(" STR_FMT ") hands what it was and what it is, and nothing more", STR_ARG(f->name));
        NOTE(l, "write void " STR_FMT "(%sWas, %sNow)", STR_ARG(m->name), one, one);
        return false;
    }
    for (int i = 0; i < takes->count; i++) {
        const param *p = takes->items[i];
        if (same_type(p->type, f->type) && !p->changes) continue;
        if (p->changes) SAY(l, p->at, "PUE0014: ON_CHANGED(" STR_FMT ") hands a copy of what it %s, so nothing may change it through " STR_FMT, STR_ARG(f->name), i ? "is" : "was", STR_ARG(p->name));
        else SAY(l, p->at, "PUE0014: " STR_FMT " is %s, and " STR_FMT " takes it as another type", STR_ARG(f->name), type, STR_ARG(m->name));
        NOTE(l, "write void " STR_FMT "(%sWas%s)", STR_ARG(m->name), one, takes->count == 2 ? text(", %sNow", one) : "");
        return false;
    }
    // The other way around in Unity, and a silent mistake here
    const str first = takes->count == 1 ? takes->items[0]->name : (str){0};
    if (str_starts_with_c(first, "New") || str_starts_with_c(first, "Now")) {
        SAY(l, takes->items[0]->at, "PUE0014: what ON_CHANGED(" STR_FMT ") hands first is what it was, as OnRep's is, and this names it " STR_FMT, STR_ARG(f->name), STR_ARG(first));
        NOTE(l, "write void " STR_FMT "(%sWas) and read " STR_FMT " for what it is now, or take both: (%sWas, %sNow)", STR_ARG(m->name), one, STR_ARG(f->name), one, one);
        return false;
    }
    return true;
}

static char *change_of(const decl *of, const field *f)
{
    return text("Changed<%s." STR_FMT ">", part_name(of), STR_ARG(f->name));
}

// The match's: its head, and each value it takes as the event has it, or a local where the method changes it
static bool changed_head(lowering *l, const method *m, const char *run, sb *head, const params *takes, const char **copies, int *copied)
{
    const decl *of = NULL;
    const field *f = watched(l, m, &of);
    if (!f || !takes_change(l, m, f, takes)) return false;
    char *name = type_name(l, f->type, f->at);
    for (int i = 0; i < takes->count; i++) {
        local *v = add_local(l, takes->items[i]->name, f->type);
        const char *from = i ? "purrChange.value" : "purrChange.old";
        if (is_changed(l, v->slot) && !m->called) copies[(*copied)++] = text("mut %s %s = %s;", name, v->out, from);
        else v->out = text("%s", from);
    }
    sb_printf(head, "%sevent(%s%s) %s(", waits(m) && !m->called ? "async " : "", change_of(of, f), takes->count ? " purrChange" : "", run);
    return true;
}

// This machine's, which Unreal runs: one tap for each field and each of its two times, since every tap says the change
static void put_changed(lowering *l, const decl *d, const method *m)
{
    const decl *of = NULL;
    const field *f = watched(l, m, &of);
    if (!f) return;
    if (!m->is_function) {
        SAY(l, m->at, "PUE0014: Unreal finds " STR_FMT " by its name, so it has to be a UFUNCTION", STR_ARG(m->name));
        NOTE(l, "write ON_CHANGED(" STR_FMT ", Local%s) UFUNCTION() void " STR_FMT "(...)", STR_ARG(f->name), m->verified ? ", Verified" : "", STR_ARG(m->name));
    }
    if (m->returns->kind != K_VOID || m->is_static) SAY(l, m->at, "PUE0014: a method that hears a change is an Actor's and returns nothing: make it void, and not static");
    if (m->order.count) SAY(l, m->order.items[0].at, "PUE0014: After and Before are for what the match runs. This machine's handlers run in the order the class has them");
    params takes = {0};
    for (int i = 0; i < m->params.count; i++) vec_push(takes, &m->params.items[i]);
    if (!takes_change(l, m, f, &takes)) return;
    const char *change = change_of(of, f);
    const char *tap = text("PurrChanged_" STR_FMT "_" STR_FMT "%s", STR_ARG(of->name), STR_ARG(f->name), m->verified ? "_Verified" : "");
    bool has_tap = false;
    for (int i = 0; i < l->taps.count; i++) has_tap |= !strcmp(l->taps.items[i], tap);
    if (!has_tap) {
        vec_push(l->taps, tap);
        put(l, m->mark_at, "[Embed] local event(%s%s heard) %s(with %s) { }", m->verified ? "verified " : "", change, tap, part_name(of));
    }
    if (l->said) sb_printf(&l->held, "on\t" STR_FMT "\t" STR_FMT "\t%s\t%s\t%s\n", STR_ARG(d->name), STR_ARG(m->name), change, m->verified ? "Verified" : "Predicted",
        m->with_owner ? "Owned" : "Every");
}
