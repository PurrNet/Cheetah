// An input's class. What a player sends is plain values, so its field has a plain value of the class (valued), which is what
// the network, a replay and a guess know of it. Match code that reads `aim.at` has an object, as anything else of that class is
// one: the same one all through a tick, whoever reads it and however often, so what one system keeps of it is what the next
// one changes. The match makes those of every player as a tick starts, beside the inputs, and lets go of them as it ends
// (gen_input_objects): between two ticks there are none, and what a match says of itself never has any.
//
// The input's own code (Sample, Sanitize, Extrapolate) fills the field in: it has an object of what's there, by the field's
// name, whose values the field gets where the code ends. An input with no such field has none of this.

static field *input_object(const decl *input, const field *f) { return f->object_at ? &input->input_objects->fields.items[f->object_at - 1] : NULL; }

// Once every field has its type
static void input_fields(checker *c, decl *input)
{
    for (int i = 0; i < input->fields.count; i++) {
        field *f = &input->fields.items[i];
        if (!holds_objects(f->type)) continue;
        if (!input->input_objects) {
            input->input_objects = NEW(decl);
            input->input_objects->kind = DECL_STRUCT;
            input->input_objects->name = input->input_objects->qualified = input->name;
            input->input_objects->at = input->at;
            input->input_objects->unit = input->unit;
            for (int k = 0; k < c->prog->inputs.count; k++) if (c->prog->inputs.items[k] == input) input->input_objects->index = k;
            c->prog->input_objects = true;
        }
        const field own = {.name = f->name, .at = f->at, .type = f->type, .type_ref = f->type_ref};
        vec_push(input->input_objects->fields, own);
        f->type = valued(c, f->type, f->at);
        f->object_at = input->input_objects->fields.count;
    }
}

// `aim.at`, in match code: the tick's object of it
static type input_object_read(expr *e, field *f, const type input)
{
    expr *const all = NEW(expr);
    all->kind = E_MEMBER;
    all->object = e->object;
    all->at = e->at;
    all->type = (type){TY_STRUCT, input.decl->input_objects};
    all->input_objects = true;
    e->object = all;
    e->member_sent = f;
    e->field = input_object(input.decl, f);
    return read_type(e->field->type);
}

// `aim.buttons.jump`, for its `.down`: whether it's pressed is what the player sent, this tick and the last
static void input_sent(expr *e)
{
    if (e->kind != E_MEMBER) return;
    if (e->object->input_objects) {
        e->object = e->object->object;
        e->field = e->member_sent;
        e->type = e->field->type;
        return;
    }
    input_sent(e->object);
    const type of = e->object->type;
    for (int i = 0; e->field && of.kind == TY_STRUCT && of.decl && i < of.decl->fields.count; i++) {
        if (!str_eq(of.decl->fields.items[i].name, e->field->name)) continue;
        e->field = &of.decl->fields.items[i];
        e->type = e->field->type;
        return;
    }
}

static bool names_field(const expr *e, const void *with) { return e->kind == E_NAME && str_eq(e->name, *(const str *)with); }

static str input_given(const field *f)
{
    sb text = {0};
    sb_printf(&text, "purr_given_" STR_FMT, STR_ARG(f->name));
    return (str){text.data, (int)text.len};
}

// The input's field itself, in its own code
static expr *input_place(field *f, const loc at)
{
    expr *e = lb_name(at, f->name);
    e->bind = BIND_FIELD;
    e->field = f;
    e->type = read_type(f->type);
    e->taken = e->prechecked = true;
    return e;
}

typedef VEC(field *) input_places;

static void input_back(const input_places *all, stmts_of *out, const loc at)
{
    for (int i = 0; i < all->count; i++) {
        expr *value = lb_name(at, input_given(all->items[i]));
        value->taken = true;
        vec_push(*out, lb_set(at, input_place(all->items[i], at), value));
    }
}

// ...before each way out of it
static void input_leaves(const input_places *all, stmt *s)
{
    if (!s) return;
    if (s->kind == S_RETURN) {
        stmts_of out = {0};
        input_back(all, &out, s->at);
        stmt *const back = NEW(stmt);
        *back = *s;
        vec_push(out, back);
        *s = *lb_block(s->at, &out);
        return;
    }
    input_leaves(all, s->then_stmt);
    input_leaves(all, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) input_leaves(all, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) input_leaves(all, s->cases.items[i].body.items[k]);
    }
}

// Before its code is checked, for the fields it names
static void input_on_entry(const decl *input, stmt *body)
{
    if (!input->input_objects || !body || body->kind != S_BLOCK) return;
    stmts_of all = {0};
    input_places places = {0};
    for (int i = 0; i < input->fields.count; i++) {
        field *f = &input->fields.items[i];
        if (!f->object_at || !find_in_stmt(body, names_field, &f->name)) continue;
        stmt *const local = lb_local(f->at, input_given(f), read_type(input_object(input, f)->type), input_place(f, f->at));
        local->called = f->name;
        vec_push(all, local);
        vec_push(places, f);
    }
    if (!places.count) return;
    const bool returns = body->stmts.count && body->stmts.items[body->stmts.count - 1]->kind == S_RETURN;
    input_leaves(&places, body);
    for (int i = 0; i < body->stmts.count; i++) vec_push(all, body->stmts.items[i]);
    if (!returns) input_back(&places, &all, body->end.line ? body->end : body->at);
    body->stmts.items = all.items;
    body->stmts.count = all.count;
    body->stmts.cap = all.cap;
}

// The field `f` of what C has at `of`, a `t`
static expr *input_part(const loc at, const char *of, const type t, field *f)
{
    expr *e = vl_member(at, vl_member(at, lb_expr(E_NAME, at), t.decl->name), f->name);
    e->object->c_constant = of;
    e->object->type = t;
    e->object->object->name = t.decl->name;
    e->object->object->bind = BIND_TYPE;
    e->object->object->type_decl = t.decl;
    e->field = f;
    e->type = read_type(f->type);
    e->object->object->prechecked = e->object->prechecked = e->prechecked = true;
    return e;
}

// What makes a player's as a tick starts, `purr_in` their input and `purr_i` whose: `<beside the inputs>.at = <a Cell of in.at>;`
static void input_filled(checker *c, decl *input)
{
    if (!input->input_objects) return;
    const unit *const was = c->unit;
    c->unit = input->unit;
    for (int i = 0; i < input->fields.count; i++) {
        field *f = &input->fields.items[i];
        if (!f->object_at) continue;
        sb whose = {0};
        sb_printf(&whose, "purr_w->purr_input_objects%d[purr_i]", input->input_objects->index);
        expr *const place = input_part(f->at, whose.data, (type){TY_STRUCT, input->input_objects}, input_object(input, f));
        place->object->input_objects = true;
        expr *const sent = input_part(f->at, "(*purr_in)", (type){TY_INPUT, input}, f);
        stmt *const fill = lb_set(f->at, place, sent);
        check_stmt(c, fill);
        vec_push(input->input_fills, fill);
    }
    c->unit = was;
}
