// SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const { return Target == Player; }: whether Player's machine predicts
// this Actor. Purr's own `predict` for the Actors of its class, asked as a player's machine starts to predict ticks, in
// place of what the project's Prediction and Prediction Range say of them. It only reads the match, and so does all it
// calls; a line in the log changes nothing. Included by lower.c, above lower_run.

#define PREDICTS "SHOULD_PREDICT() bool " STR_FMT "(FPlayerID Player) const"

// What it's declared as: a bool, of one FPlayerID. False after an error, whose lines aren't written
static bool predicts_well(lowering *l, const method *m)
{
    const str n = m->name;
    if (m->is_static) {
        SAY(l, m->at, "PUE0003: " STR_FMT " can't be static: it's asked of each Actor, or each component, of its class", STR_ARG(n));
        NOTE(l, "remove static. For Actors of several classes, write it in a USimulatedComponent that each of them has");
        return false;
    }
    if (m->returns->kind != K_BOOL) {
        SAY(l, m->at, "PUE0003: a SHOULD_PREDICT method must return bool");
        NOTE(l, "write " PREDICTS ", and return true to have Player's machine predict this", STR_ARG(n));
        return false;
    }
    const param *player = NULL;
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if (p->type->kind == K_PLAYER && !player && !p->changes) {
            player = p;
            continue;
        }
        if (p->type->kind == K_PLAYER) SAY(l, p->at, player ? "PUE0003: a SHOULD_PREDICT method can only take one FPlayerID" : "PUE0003: a SHOULD_PREDICT method can't change the FPlayerID it's given");
        else SAY(l, p->at, "PUE0003: a SHOULD_PREDICT method can only take an FPlayerID");
        NOTE(l, "write " PREDICTS "%s", STR_ARG(n), p->type->kind == K_PLAYER ? "" : ", and read what it needs from the match");
        return false;
    }
    if (player) return true;
    SAY(l, m->at, "PUE0003: a SHOULD_PREDICT method must take an FPlayerID, the player whose machine asks");
    NOTE(l, "write " PREDICTS, STR_ARG(n));
    return false;
}

// Its head, for the Actors of `one`
static void put_predicts(lowering *l, sb *head, const method *m, const run_for *one, const char *name, const char **copies, int *copied)
{
    const local *v = add_local(l, m->params.items[0].name, &t_player);
    const bool copy = is_changed(l, v->slot) && !m->called;
    if (copy) copies[(*copied)++] = text("mut PlayerID %s = %s__given;", v->out, v->out);
    sb_printf(head, "predict %s(PlayerID %s%s", name, v->out, copy ? "__given" : "");
    put_takes(l, head, m, one, true);
}

// The first thing that `m`, or something it calls, does and no SHOULD_PREDICT method may: the method that does it.
// `through`: the call of `m`'s own that leads there, NULL for a line of its own
static const method *acts_of(const lowering *l, method *m, const call_made **through)
{
    *through = NULL;
    if (m->seen == looks) return NULL;
    m->seen = looks;
    if (m->acts) return m;
    for (int i = 0; i < m->calls.count; i++) {
        const call_made *const c = &m->calls.items[i];
        const methods over = c->by_class ? overriders(l, c->to, c->to->owner) : (methods){0};
        for (int k = -1; k < over.count; k++) {
            method *const to = k < 0 ? c->to : over.items[k];
            const call_made *further;
            const method *const does = to->mark == M_PREDICT || !to->reached ? NULL : acts_of(l, to, &further); // One of them says it itself
            if (!does) continue;
            *through = c;
            return does;
        }
    }
    return NULL;
}

// ...said of each of them, once every method's lines are known
static void check_predicts(const lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *const d = l->prog.decls.items[i];
        for (int k = 0; d->simulated && k < d->methods.count; k++) {
            method *const m = d->methods.items[k];
            if (m->mark != M_PREDICT || !m->reached) continue;
            looks++;
            const call_made *through;
            const method *const does = acts_of(l, m, &through);
            if (!does) continue;
            if (!through) diag_error_rule(does->acts_at, "PUE0023: " STR_FMT " %s, and a SHOULD_PREDICT method can only read the match", STR_ARG(m->name), does->acts);
            else diag_error_rule(through->at, "PUE0023: " STR_FMT " calls " STR_FMT ", which %s%s, and a SHOULD_PREDICT method can only read the match", STR_ARG(m->name),
                STR_ARG(through->to->name), does->acts, does->owner->library ? "" : text(" (%s)", where_of(does->acts_at))); // The plugin's own line is none of the author's
            diag_note(does->reads_player ? "read what the match has: have a SIMULATE method keep it in a UPROPERTY" : "do it in a SIMULATE method");
        }
    }
}

// One that isn't where the match would ask it, or that nothing would ask. True after an error
static bool says_unasked(const method *m, const char *prediction)
{
    if (prediction && strcmp(prediction, "Delay") == 0 && !m->owner->library) {
        diag_error_rule(m->mark_at, "PUE0003: " STR_FMT " is never asked: with Delay, no machine predicts", STR_ARG(m->name));
        diag_note("remove it, or set Project Settings > Plugins > PurrNet Cheetah > Prediction to Rollback");
        return true;
    }
    const method *const base = m->owner->parent ? cpp_same_method(m->owner->parent, m) : NULL;
    if (!base || base->mark != M_PREDICT || base->is_virtual) return false;
    diag_error_rule(m->at, "PUE0003: " STR_FMT " doesn't replace " STR_FMT "'s, which isn't virtual", STR_ARG(m->name), STR_ARG(base->owner->name));
    diag_note("write SHOULD_PREDICT() virtual bool " STR_FMT " in " STR_FMT ", or give this one its own name", STR_ARG(m->name), STR_ARG(base->owner->name));
    return true;
}
