// What a filter's code does to objects, in the files whose lists, maps and classes are objects: it may make its own and
// change those, which go once it's asked (gen_filter_reads), and it changes none the match has. Included by purity.c.
//
// Each local, parameter, method's `this` and function's result is said to be the match's or not, whatever the order its code
// runs in, and the same for every call of it. What's missed changes a copy that's thrown away, so it's only not said.

enum {
    OF_MATCH = 1,   // The object itself may be one the match has
    HOLDS_MATCH = 2 // ...or one in it
};

typedef struct object_from {
    const void *of; // A local's statement, a parameter, or a declaration: what its `return`s give
    unsigned from, self; // (`self`: of a method, what it's called on)
} object_from;

typedef struct objects_walk {
    const decl *filter, *code; // code: whose body it is
    VEC(object_from) known;
    bool changed;  // Something more is known than before
    bool saying;   // All is known: what changes an object of the match's is looked for
    loc at;        // ...where the first is, in `found`
    const decl *found;
} objects_walk;

static void objects_stmt(objects_walk *w, const stmt *s);
static void objects_expr(objects_walk *w, const expr *e);

static object_from *object_known(objects_walk *w, const void *of)
{
    for (int i = 0; i < w->known.count; i++) if (w->known.items[i].of == of) return &w->known.items[i];
    const object_from one = {.of = of};
    vec_push(w->known, one);
    return &w->known.items[w->known.count - 1];
}

static void object_add(objects_walk *w, unsigned *to, const unsigned from)
{
    if ((*to | from) == *to) return;
    *to |= from;
    w->changed = true;
}

static bool is_object(const type t) { return t.kind == TY_STRUCT && t.decl && t.decl->is_shared; }

static bool holds_objects_in(const type t, type_walk *been)
{
    if (is_object(t)) return true;
    if (!t.decl || !type_walk_new(been, t.decl)) return false;
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: case TY_LIST: case TY_ARRAY: case TY_SET: case TY_MAP:
    case TY_OPTIONAL: case TY_FAILABLE: break;
    default: return false;
    }
    for (int i = 0; i < t.decl->fields.count; i++) if (holds_objects_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}

static bool holds_objects(const type t)
{
    type_walk been = {0};
    return holds_objects_in(t, &been);
}

// Where the value of `e` is from, as OF_MATCH and HOLDS_MATCH. What's in something of the match's is the match's
static unsigned objects_of(objects_walk *w, const expr *e)
{
    if (!e || !holds_objects(e->type)) return 0;
    unsigned in = 0;
    switch (e->kind) {
    case E_NULL: case E_DEFAULT: return 0;
    case E_THIS: return object_known(w, w->code)->self;
    case E_NAME:
        if (e->bind == BIND_LOCAL) return e->local->query ? OF_MATCH | HOLDS_MATCH : object_known(w, e->local)->from;
        if (e->bind == BIND_FIELD) return object_known(w, w->code)->self ? OF_MATCH | HOLDS_MATCH : 0;
        if (e->bind != BIND_PARAM || w->code == w->filter || e->param->type.kind == TY_QUERY) return OF_MATCH | HOLDS_MATCH;
        return object_known(w, e->param)->from;
    case E_MEMBER: case E_INDEX: // (A property's is what its `get` gives)
        if (e->property && e->property->get) return object_known(w, e->property->get)->from;
        return e->data_field || e->bind != BIND_NONE || objects_of(w, e->object) ? OF_MATCH | HOLDS_MATCH : 0;
    case E_CONDITIONAL: case E_COALESCE: return objects_of(w, e->lhs) | objects_of(w, e->rhs);
    case E_TRY: case E_DEFAULTED: case E_BLOCK: return objects_of(w, e->lhs);
    case E_SWITCH:
        for (int i = 0; i < e->args.count; i++) in |= objects_of(w, e->args.items[i]);
        return in;
    case E_LITERAL: case E_LIST: // A new one, with what it's given in it
        for (int i = 0; i < e->args.count; i++) in |= objects_of(w, e->args.items[i]);
        for (int i = 0; i < e->inits.count; i++) in |= objects_of(w, e->inits.items[i].value);
        return in ? HOLDS_MATCH : 0;
    case E_CALL: case E_METHOD:
        if (e->method) return object_known(w, e->method)->from;
        if (e->call == CALL_WORLD) return OF_MATCH | HOLDS_MATCH;
        in = objects_of(w, e->object);
        for (int i = 0; i < e->args.count; i++) in |= objects_of(w, e->args.items[i]);
        return in ? OF_MATCH | HOLDS_MATCH : 0;
    default: return OF_MATCH | HOLDS_MATCH;
    }
}

// `place` takes a value from `from`: what its name stands for then holds that
static void objects_put(objects_walk *w, const expr *place, const unsigned from)
{
    if (!from) return;
    const expr *root = place;
    while (root && (root->kind == E_MEMBER || root->kind == E_INDEX)) root = root->object;
    if (!root) return;
    const unsigned in = root == place ? from : HOLDS_MATCH;
    if (root->kind == E_NAME && root->bind == BIND_LOCAL) object_add(w, &object_known(w, root->local)->from, in);
    else if (root->kind == E_NAME && root->bind == BIND_PARAM && w->code != w->filter) object_add(w, &object_known(w, root->param)->from, in);
    else if (root->kind == E_THIS || (root->kind == E_NAME && root->bind == BIND_FIELD)) object_add(w, &object_known(w, w->code)->self, HOLDS_MATCH);
}

// The code changes what's at `place`: an object the match has, or not
static void objects_change(objects_walk *w, const expr *place)
{
    if (!w->saying || w->found) return;
    bool of_match = false;
    const expr *e = place;
    for (; e && (e->kind == E_MEMBER || e->kind == E_INDEX); e = e->object) {
        if (!e->object || !is_object(e->object->type)) continue;
        of_match = (objects_of(w, e->object) & OF_MATCH) != 0;
        break;
    }
    if (e && (e->kind == E_THIS || (e->kind == E_NAME && e->bind == BIND_FIELD)) && w->code->owner && w->code->owner->is_shared)
        of_match = (object_known(w, w->code)->self & OF_MATCH) != 0;
    if (!of_match) return;
    w->at = place->at;
    w->found = w->code;
}

// A list's, map's, set's or grid's own methods that leave it as it is
static bool objects_leaves(const expr *e)
{
    static const char *const leaves[] = {"Contains", "Copy", "Get", "Has", "IndexOf", "Split", "ToBytes", "TryGet"};
    for (size_t i = 0; i < sizeof leaves / sizeof leaves[0]; i++) if (str_eq_c(e->name, leaves[i])) return true;
    return false;
}

static void objects_call(objects_walk *w, const expr *e)
{
    decl *const to = e->method;
    const expr *const on = e->kind == E_METHOD && !names_no_value(e->object) ? e->object : NULL;
    if (to) {
        if (on) object_add(w, &object_known(w, to)->self, objects_of(w, on));
        else if (e->kind == E_CALL && to->owner && to->owner == w->code->owner) { // IsDead(), inside another of its type's methods
            const unsigned self = object_known(w, w->code)->self;
            object_add(w, &object_known(w, to)->self, self);
        }
        if (on && to->is_mut_method) objects_change(w, on);
    } else if (on) {
        const type_kind held = on->type.kind;
        const bool changes = e->call == CALL_RANDOM || ((held == TY_LIST || held == TY_MAP || held == TY_SET || held == TY_GRID || held == TY_ARRAY) && !objects_leaves(e));
        if (changes) objects_change(w, on);
        unsigned in = 0;
        for (int i = 0; changes && i < e->args.count; i++) in |= objects_of(w, e->args.items[i]);
        if (in) objects_put(w, on, in);
    }
    for (int i = 0; i < e->args.count; i++) {
        const expr *const arg = e->args.items[i];
        param *const p = to && i < to->params.count ? &to->params.items[i] : NULL;
        if (p && !p->is_out) object_add(w, &object_known(w, p)->from, objects_of(w, arg));
        const bool changed = arg->is_out || (p ? p->mode == PARAM_MUT || p->is_out : ((e->arg_mut | e->arg_out) >> (i < 31 ? i : 31) & 1u) != 0);
        if (!changed) continue;
        objects_change(w, arg);
        objects_put(w, arg, p ? object_known(w, p)->from : on && objects_of(w, on) ? OF_MATCH | HOLDS_MATCH : 0);
        if (arg->out_local) object_add(w, &object_known(w, arg->out_local)->from, p ? object_known(w, p)->from : e->call == CALL_WORLD || (on && objects_of(w, on)) ? OF_MATCH | HOLDS_MATCH : 0);
    }
}

static void objects_expr(objects_walk *w, const expr *e)
{
    if (!e) return;
    if (e->kind == E_CALL || e->kind == E_METHOD) objects_call(w, e);
    if (e->kind == E_MEMBER && e->property && e->property->get) object_add(w, &object_known(w, e->property->get)->self, objects_of(w, e->object));
    if (e->kind == E_STEP) objects_change(w, e->lhs);
    if (e->kind == E_IS && e->binding) object_add(w, &object_known(w, e->binding)->from, objects_of(w, e->lhs));
    if (!names_no_value(e->object)) objects_expr(w, e->object);
    for (int i = 0; i < e->args.count; i++) objects_expr(w, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) objects_expr(w, e->inits.items[i].value);
    objects_expr(w, e->lhs);
    objects_expr(w, e->rhs);
    objects_expr(w, e->cond);
    objects_stmt(w, e->block);
    objects_stmt(w, e->step);
    for (int i = 0; i < 2; i++) objects_stmt(w, e->compare[i]);
}

static void objects_stmt(objects_walk *w, const stmt *s)
{
    if (!s) return;
    const unsigned from = s->value ? objects_of(w, s->value) : 0;
    if (s->kind == S_VAR) object_add(w, &object_known(w, s)->from, from);
    else if (s->kind == S_FOREACH && !s->query) object_add(w, &object_known(w, s)->from, from ? OF_MATCH | HOLDS_MATCH : 0);
    else if (s->kind == S_RETURN) object_add(w, &object_known(w, w->code)->from, from);
    else if (s->kind == S_ASSIGN) {
        objects_put(w, s->target, from);
        objects_change(w, s->target);
    }
    objects_expr(w, s->cond);
    objects_expr(w, s->value);
    objects_expr(w, s->target);
    objects_expr(w, s->property_set);
    objects_expr(w, s->by);
    objects_expr(w, s->offset);
    objects_stmt(w, s->init);
    objects_stmt(w, s->step);
    objects_stmt(w, s->then_stmt);
    objects_stmt(w, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) objects_stmt(w, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *part = &s->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) objects_expr(w, part->labels.items[k]);
        for (int k = 0; k < part->body.count; k++) objects_stmt(w, part->body.items[k]);
    }
}

// Whether the filter, or what it calls (`code`, the filter first), changes an object the match has: whose code does, and where
static const decl *changes_match_object(const decl *const *code, const int count, loc *at)
{
    bool any = false;
    for (int i = 0; i < count; i++) any |= mask_any(code[i]->shared_writes);
    if (!any) return NULL;
    objects_walk w = {.filter = code[0]};
    while (!w.saying) {
        w.changed = false;
        for (int i = 0; i < count; i++) {
            w.code = code[i];
            objects_stmt(&w, code[i]->body);
        }
        w.saying = !w.changed;
    }
    for (int i = 0; i < count && !w.found; i++) {
        w.code = code[i];
        objects_stmt(&w, code[i]->body);
    }
    *at = w.at;
    return w.found;
}
