// A line of Purr's own code, in a game that keeps objects, that hands one place over two ways: `Refit(ship, ship.hull)`, where
// both are `mut`. In such code a `mut` parameter is the place it's given, so where Refit does `ship.hull = Hull { };` the
// other has the new hull too. Here it names an object, the one that was there when it was called, and would go on changing that.
// So it's an error at the line, where what it calls puts another in the place. A line that hands over two ways and only
// changes what's there is right. (In a language with objects a name goes on naming the old one, as C#'s does.)

// Whether a value of `t` has one of the type `of` in it, at any depth
static bool has_inside(const type t, const decl *of, type_walk *been)
{
    if (!t.decl || type_is_entity(t)) return false;
    const decl *const d = is_kept(t) ? unkept(t).decl : t.decl;
    if (d == of) return true;
    if (!type_walk_new(been, d)) return false;
    for (int i = 0; i < d->fields.count; i++) if (has_inside(d->fields.items[i].type, of, been)) return true;
    return false;
}

typedef struct put_search {
    checker *c;
    const decl *of; // What's put somewhere: a type, not the place, as another name can be the same place
    bool found;
    VEC(const decl *) been;
} put_search;

static bool puts_type(const put_search *search, const type t)
{
    type_walk been = {0};
    return has_inside(t, search->of, &been);
}

static void puts_by_stmt(const stmt *s, void *with)
{
    put_search *search = with;
    if (s->kind != S_ASSIGN || s->op != T_ASSIGN || !s->target) return;
    if (s->target->kind == E_NAME && s->target->bind == BIND_LOCAL) return; // The variable alone
    if (puts_type(search, s->target->type)) search->found = true;
}

static void puts_in(put_search *search, const decl *m);

static void puts_by_expr(const expr *e, void *with)
{
    put_search *search = with;
    if (e->kind != E_CALL && e->kind != E_METHOD) return;
    if (e->call == CALL_WORLD && str_eq_c(e->name, "Set") && e->type_decl && puts_type(search, (type){e->type_decl->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, e->type_decl})) search->found = true;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (a && a->is_out && !(a->kind == E_NAME && a->bind == BIND_LOCAL) && !a->out_local && puts_type(search, a->type)) search->found = true;
    }
    if (e->method) puts_in(search, e->method);
}

// ...by `m`, or by anything it calls
static void puts_in(put_search *search, const decl *m)
{
    for (int i = 0; i < search->been.count; i++) if (search->been.items[i] == m) return;
    vec_push(search->been, m);
    if (m->replaced_by) puts_in(search, m->replaced_by);
    if (!search->found && m->body) each_in_stmt(m->body, &(each_in){puts_by_expr, puts_by_stmt, search});
}

// Whether the place `inner` is `outer`, or in it
static bool place_within(const expr *inner, const expr *outer)
{
    for (const expr *e = inner; e; e = e->object) {
        if (same_place(e, outer)) return true;
        if (e->kind != E_MEMBER) return false;
    }
    return false;
}

// What the call `e` hands over to be changed: its argument `i`, or for -1 what its method is called on. Or NULL
static const expr *handed_place(const expr *e, const int i, bool *names)
{
    const decl *m = e->method;
    const expr *a = i < 0 ? e->object : e->args.items[i];
    if (!a || (i >= m->params.count)) return NULL;
    if (i < 0) {
        if (e->kind != E_METHOD || !(m->is_mut_method || m->changes_object)) return NULL;
        *names = is_kept(a->type);
        return a;
    }
    const param *p = &m->params.items[i];
    *names = !p->is_out && copies_to_objects(a->type);
    return p->mode == PARAM_MUT || p->names_object ? a : NULL;
}

// Whether the path `e` starts from a component or a singleton, which the World or a query is another way to
static bool of_match(const expr *e)
{
    for (; e; e = e->object) {
        if (e->type.kind == TY_COMPONENT || e->type.kind == TY_SINGLETON) return true;
        if (e->kind != E_MEMBER) return false;
    }
    return false;
}

static void check_handed_line(checker *c, const call_site *site)
{
    const expr *e = site->call;
    const decl *m = site->to;
    for (int i = -1; i < e->args.count; i++) {
        bool names = false, any = false;
        const expr *inner = handed_place(e, i, &names);
        if (!inner || !names) continue;
        const expr *outer = NULL;
        for (int k = -1; k < e->args.count && !outer; k++) {
            if (k == i) continue;
            const expr *other = handed_place(e, k, &any);
            if (other && place_within(inner, other)) outer = other;
        }
        bool world = false;
        for (int k = 0; k < m->params.count && !outer && !world; k++) {
            const param *p = &m->params.items[k];
            world = (p->type.kind == TY_WORLD ? p->mode == PARAM_MUT : p->type.kind == TY_QUERY) && of_match(inner);
        }
        if (!outer && !world) continue;
        const type kept = inner->type;
        put_search search = {.c = c, .of = is_kept(kept) ? unkept(kept).decl : kept.decl};
        puts_in(&search, m);
        if (e->block) each_in_stmt(e->block, &(each_in){puts_by_expr, puts_by_stmt, &search});
        if (!search.found) continue;
        diag_error_rule(inner->at, "'" STR_FMT "' is handed this %s two ways, and puts another in its place by one: the other would still be the old one",
                   STR_ARG(m->name), type_name(kept));
        if (outer) diag_note("hand over only what holds it, and change it by that in '" STR_FMT "'", STR_ARG(m->name));
        else diag_note("let '" STR_FMT "' find it by the World or the query alone, and change it by that", STR_ARG(m->name));
        return;
    }
}

// Once every body is checked
static void check_handed(checker *c)
{
    if (!c->prog->objects) return;
    for (int i = 0; i < c->calls.count; i++) {
        const call_site *site = &c->calls.items[i];
        const unit *in = site->from->unit;
        if (!in || objects_unit(c->prog, in) || (in->src && strcmp(in->src->path, OBJECTS_PRELUDE_PATH) == 0)) continue;
        if (site->to->is_extern || site->to->is_worker || (!site->call->args.count && !site->call->object)) continue;
        check_handed_line(c, site);
    }
}
