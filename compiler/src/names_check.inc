// Included by check.c: locals that are names for places (names.h), written as those before the line they're on is checked.
//
//     mut var row = bag.rows[Next()];      mut int purr_in0 = Next();
//     row.n += 1;                          bag.rows[purr_in0].n += 1;
//     row = Row { };                       row = Row { };
//     bag.rows.Add(row);                   bag.rows.Add(row); purr_in0 = bag.rows.count - 1;
//     row.n += 1;                          bag.rows[purr_in0].n += 1;
//
// A line that makes one a name works out each index there, once and in order, and keeps them. What the line itself does
// is then written with those. Where an object on the way is in the store, that object is kept in place of the indexes to
// it: what comes to be in its place is none of the name's.
//
//     mut var mods = bag.rows[i].mods;     Row purr_in1 = bag.rows[i];
//     mods.Add(1);                         purr_in1.mods.Add(1);
//
// A local whose own object is in the store (or is in this version of the code, which is handed some) is the object's
// number, and is written as itself.

static expr *given_copy(const expr *e);

static bool nm_same(const loc a, const loc b) { return a.line == b.line && a.col == b.col && a.file == b.file; }

// The names of the code being checked, or NULL
static const names_code *names_here(checker *c)
{
    const decl *d = c->method ? c->method : c->system;
    if (!c->prog->names || !d) return NULL;
    if (c->names_for != d) {
        c->names_for = d;
        c->names = names_of(c->prog->names, d);
        c->names_gone = c->names ? arena_alloc((size_t)c->names->locals.count + 1u) : NULL;
        if (c->names) memset(c->names_gone, 0, (size_t)c->names->locals.count + 1u);
    }
    return c->names;
}

static str nm_temp(const int number)
{
    sb text = {0};
    sb_printf(&text, "purr_in%d", number);
    return (str){text.data, (int)text.len};
}

typedef enum nm_is { NM_UNKNOWN, NM_NAME, NM_KEPT } nm_is;

// What a local is in this version of the code: a name to write as its place, an object's number, or not declared yet
static nm_is nm_what(const checker *c, const int local)
{
    const name_local *l = &c->names->locals.items[local];
    if (l->no) return NM_KEPT;
    if (c->names_gone[local]) return NM_NAME;
    type t = T_ERR;
    if (l->param >= 0) t = c->names_for->params.items[l->param].type;
    else {
        for (int i = c->locals.count - 1; i >= 0 && t.kind == TY_ERROR; i--) {
            if (nm_same(c->locals.items[i]->at, l->at) && str_eq(c->locals.items[i]->name, l->name)) t = c->locals.items[i]->type;
        }
        if (l->entry && t.kind == TY_STRUCT) t = t.decl->fields.items[1].type;
    }
    return t.kind == TY_ERROR ? NM_UNKNOWN : is_kept(t) ? NM_KEPT : NM_NAME;
}

// The type of an expression that isn't checked yet, which stays so
static type nm_type(checker *c, const expr *e)
{
    const bool quiet = diag_quiet_warnings(true);
    const type t = check_expr_any(c, given_copy(e));
    diag_quiet_warnings(quiet);
    return t;
}

// The type of the local a place starts from
static type nm_local_type(checker *c, const stmt *local)
{
    for (int i = c->locals.count - 1; i >= 0; i--) {
        if (nm_same(c->locals.items[i]->at, local->at) && str_eq(c->locals.items[i]->name, local->name)) return c->locals.items[i]->type;
    }
    return kept_here(c, name_type_again(c->prog, local->type), PLACE_LOCAL, local->at, local->at); // Not declared yet
}

// The last step before the whole place that has an object in the store, or -1: a name starts from that one
static int nm_held(checker *c, const name_path *path, type *held)
{
    const expr *root = path->root;
    type t = root->kind == E_NAME && root->bind == BIND_LOCAL ? nm_local_type(c, root->local) : T_ERR;
    if (t.kind == TY_ERROR && (root->kind != E_NAME || root->bind != BIND_LOCAL)) {
        expr *from = lb_expr(root->kind, c->names->at);
        from->name = root->name;
        t = nm_type(c, from);
    }
    int last = -1;
    for (int i = 0; i < path->steps.count && t.kind != TY_ERROR; i++) {
        if (is_kept(t)) {
            last = i;
            *held = t;
        }
        const name_step *s = &path->steps.items[i];
        if (!s->field.len && is_box(t)) t = t.decl->fields.items[0].type;
        type in = T_ERR;
        if (s->field.len) {
            for (int k = 0; t.decl && k < t.decl->fields.count; k++) if (str_eq(t.decl->fields.items[k].name, s->field)) in = t.decl->fields.items[k].type;
        } else if (t.kind == TY_LIST) in = list_element(t);
        else if (t.kind == TY_ARRAY) in = t.decl->fields.items[0].type;
        else if (t.kind == TY_MAP) in = t.decl->fields.items[1].type;
        t = in;
    }
    return last;
}

// The first `count` steps of the place, as it was where the local was made its name
static expr *nm_chain(checker *c, const name_path *path, const int count, const loc at)
{
    type held;
    const int from = nm_held(c, path, &held);
    expr *e = from >= 0 ? lb_name(at, nm_temp(path->handle)) : lb_expr(path->root->kind, at);
    if (from < 0) e->name = path->root->name;
    for (int i = from < 0 ? 0 : from; i < count; i++) {
        const name_step *s = &path->steps.items[i];
        expr *in = lb_expr(s->field.len ? E_MEMBER : E_INDEX, at);
        in->object = e;
        if (s->field.len) in->member = s->field;
        else in->lhs = lb_name(at, nm_temp(s->temp));
        e = in;
    }
    return e;
}

static void nm_use(const expr *in, void *with)
{
    checker *const c = with;
    expr *const e = (expr *)in;
    if (e->kind == E_MEMBER && e->object->kind == E_NAME && !str_eq_c(e->member, "value")) { // A map's entry's key is the loop's
        for (int i = 0; i < c->names->locals.count; i++) if (c->names->locals.items[i].entry && str_eq(c->names->locals.items[i].name, e->object->name)) return;
    }
    const bool copy = e->kind == E_METHOD && str_eq_c(e->name, "Copy") && !e->args.count; // Checked, `row.Copy()` is a `row` that's there
    expr *const name = copy || e->kind == E_MEMBER ? e->object : e;
    if (!name || name->kind != E_NAME) return;
    for (int i = 0; i < c->names->uses.count; i++) {
        const name_use *u = &c->names->uses.items[i];
        const name_local *l = &c->names->locals.items[u->local];
        if (u->is < NAME_PATHS || !nm_same(u->at, copy ? e->at : name->at) || !str_eq(l->name, name->name) || l->entry != (e->kind == E_MEMBER)) continue;
        if (nm_what(c, u->local) != NM_NAME) return;
        const name_path *path = &l->paths.items[u->is - NAME_PATHS];
        expr *const at = copy ? name : e;
        const bool out = at->is_out;
        *at = *nm_chain(c, path, path->steps.count, name->at);
        at->is_out = out;
        return;
    }
}

static void nm_no_stmt(const stmt *s, void *with)
{
    (void)s;
    (void)with;
}

static void nm_uses_in(checker *c, const expr *e) { if (e) each_in_expr(e, &(each_in){nm_use, nm_no_stmt, c}); }

// Each use in the line itself, and not in the statements in it
static void nm_uses(checker *c, stmt *s)
{
    nm_uses_in(c, s->value);
    nm_uses_in(c, s->target);
    nm_uses_in(c, s->cond);
    nm_uses_in(c, s->by);
    nm_uses_in(c, s->offset);
    if (s->kind != S_FOR) return;
    if (s->init) nm_uses(c, s->init);
    if (s->step) nm_uses(c, s->step);
}

// What a line keeps of a place: a temporary, and what it has
typedef struct nm_part {
    int temp;
    type holds;
    expr *value;
} nm_part;

typedef VEC(nm_part) nm_parts_of;

static void nm_part_add(const checker *c, nm_parts_of *parts, const int temp, const type held, expr *value)
{
    const type t = c->names->temps.items[temp];
    const nm_part one = {temp, t.kind == TY_ERROR ? held : name_type_again(c->prog, t), value};
    vec_push(*parts, one);
}

// What there is to keep of `e`, which is the first `count` steps of `path`, in order: the object it starts from, where
// that's in the store, and what's at each index after it
static void nm_parts(checker *c, expr *e, const name_path *path, const int count, nm_parts_of *parts)
{
    type held = T_ERR;
    if (count == nm_held(c, path, &held)) {
        nm_part_add(c, parts, path->handle, held, e);
        return;
    }
    if (!count) return;
    nm_parts(c, e->object, path, count - 1, parts);
    if (!path->steps.items[count - 1].field.len) nm_part_add(c, parts, path->steps.items[count - 1].temp, T_ERR, e->lhs);
}

typedef VEC(expr *) exprs_of;

static bool nm_reads(const expr *e, const str name)
{
    if (!e) return false;
    if (e->kind == E_NAME && str_eq(e->name, name)) return true;
    if (nm_reads(e->object, name) || nm_reads(e->lhs, name) || nm_reads(e->rhs, name) || nm_reads(e->cond, name)) return true;
    for (int i = 0; i < e->args.count; i++) if (nm_reads(e->args.items[i], name)) return true;
    for (int i = 0; i < e->inits.count; i++) if (nm_reads(e->inits.items[i].value, name)) return true;
    return e->block || e->lambda_body; // (Whatever is in there)
}

static void nm_add(stmts_of *all, stmt *s)
{
    s->named = true;
    vec_push(*all, s);
}

static stmt *nm_declare(const loc at, const nm_part *part)
{
    return lb_local(at, nm_temp(part->temp), part->holds, part->value ? part->value : part->holds.kind == TY_INT ? lb_int(at, 0) : lb_expr(E_DEFAULT, at));
}

// Keeps the parts in the place's temporaries: ones no line has declared yet, or all at once
static void nm_keep(checker *c, stmts_of *before, const nm_parts_of *parts, const bool declares, const loc at)
{
    bool several = false;
    for (int i = 1; i < parts->count; i++) {
        for (int k = 0; k < i; k++) several |= nm_reads(parts->items[i].value, nm_temp(parts->items[k].temp));
    }
    exprs_of now = {0};
    for (int i = 0; i < parts->count; i++) {
        expr *value = parts->items[i].value;
        if (several && !declares) { // One reads what another sets
            sb text = {0};
            sb_printf(&text, "purr_new%d", c->names_new++);
            const str name = {text.data, (int)text.len};
            nm_add(before, lb_local(at, name, parts->items[i].holds, value));
            value = lb_name(at, name);
        }
        vec_push(now, value);
    }
    for (int i = 0; i < now.count; i++) {
        const nm_part one = {parts->items[i].temp, parts->items[i].holds, now.items[i]};
        nm_add(before, declares ? nm_declare(at, &one) : lb_set(at, lb_name(at, nm_temp(one.temp)), one.value));
    }
}

// The temporaries of a local, but those of the place `but`
static void nm_declare_all(checker *c, stmts_of *before, const name_local *l, const int but, const loc at)
{
    for (int i = 0; i < l->paths.count; i++) {
        const name_path *path = &l->paths.items[i];
        if (i == but) continue;
        type held = T_ERR;
        const int from = nm_held(c, path, &held);
        nm_parts_of parts = {0};
        if (from >= 0) nm_part_add(c, &parts, path->handle, held, NULL);
        for (int k = from < 0 ? 0 : from; k < path->steps.count; k++) {
            if (!path->steps.items[k].field.len) nm_part_add(c, &parts, path->steps.items[k].temp, T_ERR, NULL);
        }
        for (int k = 0; k < parts.count; k++) nm_add(before, nm_declare(at, &parts.items[k]));
    }
}

// After a line, `to`'s temporaries as those of the same steps of another place: the first `deep` of them of `of`, and the
// rest of `was`, which starts there
static void nm_as(checker *c, stmts_of *after, const name_path *to, const name_path *of, const name_path *was, const int deep, const loc at)
{
    type held;
    const int from = nm_held(c, to, &held);
    if (from >= 0) nm_add(after, lb_set(at, lb_name(at, nm_temp(to->handle)), lb_name(at, nm_temp((from < deep ? of : was)->handle))));
    for (int x = to->steps.count - 1; x >= (from < 0 ? 0 : from); x--) {
        const name_step *one = &to->steps.items[x];
        if (!one->field.len) nm_add(after, lb_set(at, lb_name(at, nm_temp(one->temp)), lb_name(at, nm_temp((x < deep ? &of->steps.items[x] : &was->steps.items[x - deep])->temp))));
    }
}

static const type_ref *type_ref_or_text(const type_ref *r, str text);

// Whether a local, declared with a value of the type `t`, has an object in the store
static bool nm_kept(checker *c, const stmt *s, const type t)
{
    return is_kept(s->type_name.len ? resolve_type(c, type_ref_or_text(s->type_ref, s->type_name), PLACE_LOCAL, s->at) : kept_here(c, t, PLACE_LOCAL, s->at, s->at));
}

typedef struct nm_out {
    loc at;
    expr *call;
} nm_out;

static void nm_find_out(const expr *e, void *with)
{
    nm_out *const f = with;
    if (e->kind == E_METHOD && nm_same(e->at, f->at) && str_eq_c(e->name, "TryGet")) f->call = (expr *)e;
}

static void nm_find_out_in(nm_out *f, const expr *e) { if (e) each_in_expr(e, &(each_in){nm_find_out, nm_no_stmt, f}); }

// `var x = ...;` where the place says it all: gone, or left for the object it has later
static bool nm_drops(checker *c, stmt *s, const int local, const type t)
{
    if (!c->names->locals.items[local].own) {
        c->names_gone[local] = true;
        return true;
    }
    if (s->kind == S_ASSIGN) return true;
    s->value = lb_expr(E_DEFAULT, s->at);
    if (!s->type_name.len) {
        s->typed = true;
        s->type = t;
    }
    s->is_mut = true;
    s->read = true;
    return false;
}

static stmt *nm_block(stmt *s)
{
    if (!s || s->kind == S_BLOCK) return s;
    stmts_of one = {0};
    vec_push(one, s);
    return lb_block(s->at, &one);
}

static bool nm_acts_at(const names_code *n, const stmt *s)
{
    for (int i = 0; s && i < n->acts.count; i++) if (n->acts.items[i].of == s->kind && nm_same(n->acts.items[i].at, s->at)) return true;
    return false;
}

// `foreach (var x in bag.rows)`: by the elements' places, for a list or an array, or by the keys of a map. One of objects
// in the store stays as it is
static stmt *nm_loop(checker *c, stmt *s, const name_act *a, stmts_of *before)
{
    const name_local *l = &c->names->locals.items[a->local];
    const name_path *path = &l->paths.items[a->path];
    type over = nm_type(c, s->value);
    if (is_box(over)) over = over.decl->fields.items[0].type;
    const type element = over.kind == TY_ARRAY ? over.decl->fields.items[0].type : over.kind == TY_LIST ? list_element(over)
                       : over.kind == TY_MAP ? over.decl->fields.items[1].type : T_ERR;
    if (element.kind == TY_ERROR || is_kept(element)) return s;
    const loc at = s->at;
    nm_parts_of parts = {0};
    nm_parts(c, s->value, path, path->steps.count - 1, &parts);
    // What the list is said with, once; and the element's own in each round
    const int last = path->steps.items[path->steps.count - 1].temp;
    stmts_of body = {0};
    nm_keep(c, before, &parts, true, at);
    nm_declare_all(c, before, l, a->path, at);
    expr *list = nm_chain(c, path, path->steps.count - 1, at);
    nm_parts_of own = {0};
    if (l->entry) {
        expr *key = lb_expr(E_MEMBER, at);
        key->object = lb_name(at, s->name);
        key->member = str_from("key");
        nm_part_add(c, &own, last, T_ERR, key);
        nm_add(&body, nm_declare(at, &own.items[0]));
        for (int i = 0; i < s->then_stmt->stmts.count; i++) vec_push(body, s->then_stmt->stmts.items[i]);
        s->then_stmt->stmts.items = body.items;
        s->then_stmt->stmts.count = body.count;
        s->then_stmt->stmts.cap = body.cap;
        s->value = list;
        return s;
    }
    sb text = {0};
    sb_printf(&text, "purr_new%d", c->names_new++);
    const str place = {text.data, (int)text.len};
    nm_part_add(c, &own, last, T_ERR, lb_name(at, place));
    nm_add(&body, nm_declare(at, &own.items[0]));
    if (l->own) nm_add(&body, lb_local(s->at, s->name, element, lb_expr(E_DEFAULT, at))); // `x` for one it's given later
    else c->names_gone[a->local] = true;
    for (int i = 0; i < s->then_stmt->stmts.count; i++) vec_push(body, s->then_stmt->stmts.items[i]);
    stmt *loop = lb_stmt(S_FOR, at);
    loop->init = lb_local(at, place, T_INT_, lb_int(at, 0));
    loop->init->loop_var = true;
    loop->cond = lb_binary(at, T_LT, lb_name(at, place), over.kind == TY_ARRAY ? lb_int(at, over.decl->array_length) : lb_count(at, list));
    loop->step = lb_set(at, lb_name(at, place), lb_int(at, 1));
    loop->step->op = T_PLUS_ASSIGN;
    loop->then_stmt = lb_block(at, &body);
    loop->then_stmt->end = s->then_stmt->end;
    return loop;
}

typedef struct nm_made {
    checker *c;
    const stmt *line;
    stmts_of *before;
} nm_made;

// A local declared with an object of its own, whose places come later: their temporaries
static void nm_declared(const stmt *s, void *with)
{
    const nm_made *const m = with;
    const names_code *n = m->c->names;
    for (int i = 0; i < n->locals.count; i++) {
        const name_local *l = &n->locals.items[i];
        if (l->no || !nm_same(l->at, s->at) || !str_eq(l->name, s->name)) continue;
        for (int k = 0; k < n->acts.count; k++) if (n->acts.items[k].kind == NAME_BINDS && n->acts.items[k].local == i && nm_same(n->acts.items[k].at, m->line->at)) return;
        nm_declare_all(m->c, m->before, l, -1, m->line->at);
        ((stmt *)s)->read = true;
        return;
    }
}

static void nm_no_expr(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

static void nm_own(checker *c, stmt *s, stmts_of *before)
{
    nm_made made = {c, s, before};
    const each_in each = {nm_no_expr, nm_declared, &made};
    if (s->kind == S_VAR) nm_declared(s, &made);
    if (s->kind == S_FOREACH) { // In each round
        stmts_of all = {0};
        made.before = &all;
        nm_declared(s, &made);
        for (int i = 0; all.count && i < s->then_stmt->stmts.count; i++) vec_push(all, s->then_stmt->stmts.items[i]);
        if (all.count) s->then_stmt->stmts.items = all.items, s->then_stmt->stmts.count = all.count, s->then_stmt->stmts.cap = all.cap;
        made.before = before;
    }
    if (s->value) each_in_expr(s->value, &each);
    if (s->cond) each_in_expr(s->cond, &each);
}

// The `i`th line of a block, before it's checked: written with the places its names are for, and with what has to come
// before and after it beside it
static void names_line(checker *c, stmts_of *list, const int i)
{
    stmt *s = list->items[i];
    if (s->named) return;
    s->named = true;
    const names_code *n = names_here(c);
    if (!n) return;
    for (int i = 0; s->kind == S_VAR && !s->is_mut && i < n->locals.count; i++) { // What a name changes is in it
        for (int k = 0; k < n->locals.items[i].paths.count; k++) {
            const expr *root = n->locals.items[i].paths.items[k].root;
            if (root->kind == E_NAME && root->bind == BIND_LOCAL && nm_same(root->local->at, s->at) && str_eq(root->local->name, s->name)) s->is_mut = true;
        }
    }
    if (s->kind == S_IF || s->kind == S_WHILE || s->kind == S_FOR || s->kind == S_FOREACH || s->kind == S_PARALLEL) {
        s->then_stmt = nm_block(s->then_stmt);
        s->else_stmt = nm_block(s->else_stmt);
    }
    if (s->kind == S_FOR && nm_acts_at(n, s->init)) { // What its first part does is lines of their own
        stmts_of both = {0};
        vec_push(both, s->init);
        vec_push(both, s);
        s->init = NULL;
        s->named = false;
        list->items[i] = lb_block(s->at, &both);
        list->items[i]->named = true;
        return;
    }
    nm_uses(c, s);
    const loc at = s->at;
    stmts_of before = {0}, after = {0};
    nm_own(c, s, &before);
    if (!nm_acts_at(n, s) && !before.count) return;
    bool gone = false;
    expr *const put_in = s->kind == S_ASSIGN ? s->target : s->kind == S_EXPR ? s->value : NULL;
    const name_path *home = NULL; // Where the line puts something, in one of the names for it
    for (int k = 0; k < n->acts.count; k++) {
        const name_act *a = &n->acts.items[k];
        if (a->of != s->kind || !nm_same(a->at, at)) continue;
        const name_local *l = &n->locals.items[a->local];
        if (l->no) continue;
        const name_path *path = &l->paths.items[a->path];
        const int last = path->steps.count - 1;
        nm_parts_of parts = {0};
        if (a->kind != NAME_BINDS && nm_what(c, a->local) != NM_NAME) continue;
        switch (a->kind) {
        case NAME_BINDS: {
            if (s->kind == S_FOREACH) {
                s = nm_loop(c, s, a, &before);
                break;
            }
            if (a->call.line) { // TryGet
                nm_out found = {a->call, NULL};
                nm_find_out_in(&found, s->value);
                nm_find_out_in(&found, s->cond);
                expr *e = found.call;
                const expr *made = e->args.items[1];
                const bool declares = made->out_local != NULL;
                type map = nm_type(c, e->object);
                if (is_box(map)) map = map.decl->fields.items[0].type;
                if (declares) made->out_local->is_mut = true;
                if (map.kind == TY_MAP && is_kept(map.decl->fields.items[1].type)) break;
                nm_parts(c, e->object, path, last, &parts);
                nm_part_add(c, &parts, path->steps.items[last].temp, T_ERR, e->args.items[0]);
                if (declares) nm_declare_all(c, &before, l, a->path, at);
                nm_keep(c, &before, &parts, declares, at);
                e->object = nm_chain(c, path, last, e->at);
                e->args.items[0] = lb_name(e->at, nm_temp(path->steps.items[last].temp));
                if (!l->own) {
                    e->name = str_from("Has");
                    e->args.count = 1;
                    c->names_gone[a->local] = true;
                }
                nm_uses(c, s); // What the line asks of it itself
                break;
            }
            const bool declares = s->kind == S_VAR;
            const type t = nm_type(c, s->value);
            if (declares ? nm_kept(c, s, t) : nm_what(c, a->local) == NM_KEPT) break;
            if (declares) nm_declare_all(c, &before, l, a->path, at);
            nm_parts(c, s->value, path, last + 1, &parts);
            nm_keep(c, &before, &parts, declares, at);
            gone = nm_drops(c, s, a->local, t);
            break;
        }
        case NAME_TAKES:
            if (a->late) { // What goes there is worked out while the object's still there
                sb text = {0};
                sb_printf(&text, "purr_new%d", c->names_new++);
                const str held = {text.data, (int)text.len};
                stmt *first = lb_stmt(S_VAR, at);
                first->name = held;
                first->name_at = at;
                first->value = s->value;
                first->read = true;
                nm_add(&before, first);
                s->value = lb_name(at, held);
                s->target = nm_chain(c, path, last + 1, at);
            }
            nm_add(&before, lb_set(at, lb_name(at, l->name), nm_chain(c, path, last + 1, at)));
            break;
        case NAME_PUTS:
        case NAME_GOES: {
            if (a->by >= 0) { // In the object that `by` had: from where that is now
                const name_path *was = &l->paths.items[a->was];
                stmts_of set = {0};
                nm_as(c, &set, path, home, was, last + 1 - was->steps.count, at);
                for (int x = 0; x < set.count; x++) vec_push(after, set.items[x]);
                break;
            }
            if (home) { // Another name for the same place
                nm_as(c, &after, path, home, NULL, last + 1, at);
                break;
            }
            home = path;
            if (s->kind == S_ASSIGN) {
                nm_parts(c, put_in, path, last + 1, &parts);
                nm_keep(c, &before, &parts, false, at);
                s->target = nm_chain(c, path, last + 1, at);
                break;
            }
            nm_parts(c, put_in->object, path, last, &parts);
            const bool insert = put_in->args.count == 2;
            if (insert) nm_part_add(c, &parts, path->steps.items[last].temp, T_ERR, put_in->args.items[0]);
            nm_keep(c, &before, &parts, false, at);
            put_in->object = nm_chain(c, path, last, put_in->at);
            const str place = nm_temp(path->steps.items[last].temp);
            if (insert) put_in->args.items[0] = lb_name(at, place);
            else nm_add(&after, lb_set(at, lb_name(at, place), lb_binary(at, T_MINUS, lb_count(at, nm_chain(c, path, last, at)), lb_int(at, 1))));
            break;
        }
        }
    }
    // The line, and what goes with it, in its place
    s->named = true;
    stmts_of all = {0};
    for (int k = 0; k < i; k++) vec_push(all, list->items[k]);
    for (int k = 0; k < before.count; k++) vec_push(all, before.items[k]);
    if (!gone) vec_push(all, s);
    for (int k = 0; k < after.count; k++) vec_push(all, after.items[k]);
    if (gone && !before.count && !after.count) vec_push(all, lb_block(at, &(stmts_of){0}));
    for (int k = i + 1; k < list->count; k++) vec_push(all, list->items[k]);
    *list = all;
}

// The parameters that become names in the code: their places, before its first line
static void names_params(checker *c, stmt *body)
{
    const names_code *n = names_here(c);
    stmts_of all = {0};
    for (int i = 0; n && i < n->locals.count; i++) {
        if (n->locals.items[i].param >= 0 && !n->locals.items[i].no) nm_declare_all(c, &all, &n->locals.items[i], -1, n->at);
    }
    if (!all.count) return;
    for (int i = 0; i < body->stmts.count; i++) vec_push(all, body->stmts.items[i]);
    body->stmts.items = all.items;
    body->stmts.count = all.count;
    body->stmts.cap = all.cap;
}

// `async void Later(mut List<int> x)`: in a language with objects the task has a name for the object it's handed, as any
// code has, and the caller's line goes on beside it. So what it's handed is only read, and `x` is a local that names it,
// `mut var x = purr_given_x;`, which the task keeps from one step to the next. Each time the game is compiled, before its
// code is checked. (A plain value by `ref`, which no async code of C# can take, stays an error)
static void task_names(const checker *c, decl *fn)
{
    if (!in_objects(c) || !fn->body || fn->body->kind != S_BLOCK) return;
    stmts_of all = {0};
    for (int i = 0; i < fn->params.count; i++) {
        param *p = &fn->params.items[i];
        if ((p->mode != PARAM_MUT && !p->names_object) || p->is_out) continue;
        if (!is_collection(p->type) && !is_kept(p->type) && (p->type.kind != TY_STRUCT || !object_class(c->prog, p->type.decl))) continue;
        sb text = {0};
        sb_printf(&text, "purr_given_" STR_FMT, STR_ARG(p->name));
        const str given = {text.data, (int)text.len};
        stmt *local = lb_local(p->name_at, p->name, (type){0}, lb_name(p->name_at, given));
        local->typed = false;
        vec_push(all, local);
        p->mode = PARAM_READ;
        p->name = given;
    }
    if (!all.count) return;
    for (int i = 0; i < fn->body->stmts.count; i++) vec_push(all, fn->body->stmts.items[i]);
    fn->body->stmts.items = all.items;
    fn->body->stmts.count = all.count;
    fn->body->stmts.cap = all.cap;
}

// ---- A call that changes an element ----

// Whether working `e` out does something, or says something else after a call
static bool nm_runs(const expr *e)
{
    if (!e) return false;
    if (e->lambda || e->block || e->method || e->property) return true;
    switch (e->kind) {
    case E_CALL: case E_METHOD: case E_AWAIT: case E_STEP: case E_BLOCK: case E_TRY: case E_DEFAULTED: return true;
    default: break;
    }
    for (int i = 0; i < e->args.count; i++) if (nm_runs(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (nm_runs(e->inits.items[i].value)) return true;
    return nm_runs(e->object) || nm_runs(e->lhs) || nm_runs(e->rhs) || nm_runs(e->cond);
}

static str nm_named(const char *what, const int depth, const int number)
{
    sb text = {0};
    sb_printf(&text, "purr_%s%d_%d", what, depth, number);
    return (str){text.data, (int)text.len};
}

// The checked expression `e` kept in a local before the call, and the name for it in its place
static void nm_first(checker *c, stmts_of *all, expr *e, const str name)
{
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    held->prechecked = true;
    vec_push(*all, lb_local(e->at, name, e->type, held));
    *e = *lb_name(e->at, name);
}

// A checked place, to check again: without the step into what an object in the store has, which checking puts there
static expr *nm_again(const expr *place)
{
    expr *same = given_copy(place);
    for (expr *e = same; e; e = e->object, place = place->object) {
        e->around = e->prechecked = false;
        if (place->object && place->object->kind == E_MEMBER && is_box(place->object->object->type)) {
            e->object = e->object->object;
            place = place->object;
        }
    }
    return same;
}

// `rows[Next()].Take(x)`, whose Take may move the rows, and `Give(c, rows[i])`, which has all of `c`: the element is
// handed over as a copy, and put back where it was once the call is done, if the function changes it by that. (Where it
// changes the element by another way too, the proof keeps it in the store.) What the line works out first is worked out
// first, in its order:
//
//     int purr_at = Next(); mut Row purr_held = rows[purr_at]; purr_held.Take(x); rows[purr_at] = purr_held;
static type call_around(checker *c, expr *e, const type gives)
{
    typedef struct operand_of {
        expr *e;
        const param *p; // NULL for what a method is called on
    } operand_of;
    VEC(operand_of) operands = {0};
    if (gives.kind == TY_ERROR || !e->method || (e->kind == E_METHOD && !e->object)) return gives;
    bool any = false, runs = false;
    if (e->kind == E_METHOD && e->method->owner) vec_push(operands, ((operand_of){e->object, NULL}));
    for (int i = 0; i < e->args.count && i < e->method->params.count; i++) {
        const int k = i < e->arg_order.count ? e->arg_order.items[i] : i;
        vec_push(operands, ((operand_of){e->args.items[k], &e->method->params.items[k]}));
    }
    for (int i = 0; i < operands.count; i++) {
        any |= operands.items[i].e->around;
        runs |= nm_runs(operands.items[i].e);
    }
    if (!any) return gives;
    if (c->prog->sharing) { // Found by the first compile, whose proof reads what's written
        c->prog->goes_around = true;
        return gives;
    }
    const loc at = e->at, end = e->end;
    const int depth = ++c->list_blocks;
    const int errors = diag_error_count();
    int number = 0;
    push_scope(c);
    expr *call = NEW(expr);
    *call = *e;
    moved_expr(c, e, call);
    stmts_of all = {0}, back = {0};
    for (int i = 0; i < operands.count; i++) {
        const operand_of *one = &operands.items[i];
        const bool changed = one->p ? one->p->mode == PARAM_MUT : e->method->is_mut_method;
        if (one->e->around) {
            VEC(expr *) at_index = {0};
            for (expr *in = one->e; in->kind == E_MEMBER || in->kind == E_INDEX; in = in->object) if (in->kind == E_INDEX) vec_push(at_index, in->lhs);
            for (int k = at_index.count - 1; k >= 0; k--) {
                expr *index = at_index.items[k];
                if (index->kind != E_INT && !(index->kind == E_NAME && str_starts_with_c(index->name, "purr_in"))) nm_first(c, &all, index, nm_named("at", depth, number++));
            }
        } else if (runs && !changed && !(one->p && one->p->is_out) && !one->e->lambda && one->e->type.kind != TY_WORLD
                   && one->e->type.kind != TY_QUERY && one->e->type.kind != TY_INPUT && one->e->type.kind != TY_ACTION) {
            nm_first(c, &all, one->e, nm_named("of", depth, number++));
        }
    }
    for (int i = 0; i < operands.count; i++) {
        expr *one = operands.items[i].e;
        if (!one->around) continue;
        const str name = nm_named("held", depth, number++);
        if (!sharing_only_reads(c->prog->proof, e->method, operands.items[i].p ? (int)(operands.items[i].p - e->method->params.items) : e->method->params.count)) {
            expr *value = lb_name(at, name);
            value->taken = true;
            vec_push(back, lb_set(at, nm_again(one), value));
        }
        vec_push(all, lb_local(at, name, one->type, nm_again(one)));
        *one = *lb_name(one->at, name);
    }
    for (int i = 0; i < all.count; i++) check_stmt(c, all.items[i]);
    for (int i = 0; i < operands.count; i++) {
        const operand_of *one = &operands.items[i];
        if (one->e->kind != E_NAME || !str_starts_with_c(one->e->name, "purr_")) continue;
        check_expr_any(c, one->e);
        if (one->p ? one->p->mode == PARAM_MUT : e->method->is_mut_method) check_writable(c, one->e, e->method, one->p);
    }
    call->type = gives;
    call->prechecked = true;
    const str gave = nm_named("gave", depth, number);
    stmt *line = gives.kind == TY_VOID ? lb_stmt(S_EXPR, at) : lb_local(at, gave, gives, call);
    line->value = call;
    vec_push(all, line);
    check_stmt(c, line);
    for (int i = 0; i < back.count; i++) {
        check_stmt(c, back.items[i]);
        vec_push(all, back.items[i]);
    }
    expr *result = gives.kind == TY_VOID ? lb_int(at, 0) : lb_name(at, gave);
    check_expr_any(c, result);
    pop_scope(c);
    c->list_blocks--;
    *e = *lb_expr(E_BLOCK, at);
    e->end = end;
    e->block = lb_block(at, &all);
    e->lhs = result;
    e->around = true;
    e->prechecked = true;
    return e->type = diag_error_count() == errors ? gives : T_ERR;
}
