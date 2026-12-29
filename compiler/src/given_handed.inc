// A function's `in Unit from`: it's handed the component itself, to read, as a class's object is handed over in the
// languages games are written in. It gets the value, as it does of any parameter. Where it or what it calls may then
// change such a component, of the same entity for all it knows, `from` is read through the World from there on, and whose
// it is comes with it, as one more thing the function is given (GIVEN_OWNER): each call says it of what it passes there.
// Something that is nobody's (a component as the tick started, a copy in a local) stays what it was. Included by given.inc.

// Whose component a call passes, as its text says while the names around it are known (given_call.whose)
enum { GIVEN_NOBODYS, GIVEN_KNOWN, GIVEN_MINE, GIVEN_HANDED };

static given_handed *given_handed_named(const given_code *code, const str name)
{
    for (int i = 0; i < code->handed.count; i++)
        if (str_eq(code->handed.items[i].name, name)) return &code->handed.items[i];
    return NULL;
}

static given_need *given_owner(given_code *code, const int arg)
{
    const given_need owner = {.kind = GIVEN_OWNER, .arg = arg};
    return given_find(code, &owner);
}

// Whose component a `var unit = world.Get<Unit>(entity)` or a TryGet of that name gave, or NULL where `entity` may not say
// the same any more
static const expr *given_got_of(const given_code *code, const str name)
{
    for (int i = code->got.count - 1; i >= 0; i--) {
        if (!str_eq(code->got.items[i], name)) continue;
        const expr *of = code->got_at.items[i], *root = of;
        while (root && given_is_cast(root)) root = root->args.items[0];
        if (!root || (root->kind != E_THIS && root->kind != E_NAME)) return NULL;
        for (int k = 0; root->kind == E_NAME && k < code->assigned.count; k++)
            if (str_eq(code->assigned.items[k], root->name)) return NULL;
        return of;
    }
    return NULL;
}

// The row `row.unit` is a binding of, by its place in the walk, or -1
static int given_row_of(const given_walk *w, const expr *e)
{
    if (e->kind != E_MEMBER || e->object->kind != E_NAME) return -1;
    for (int i = w->rows.count - 1; i >= 0; i--) {
        if (!str_eq(w->rows.items[i].name, e->object->name)) continue;
        const param *query = &w->rows.items[i].query->as;
        for (int k = 0; k < query->query.count; k++) {
            const param *p = &query->query.items[k];
            if (param_binding(p) && !p->previous && !p->verified && str_eq(p->name, e->member)) return i;
        }
        return -1;
    }
    return -1;
}

// Notes on what a call passes whose component it is
static void given_note_whose(given_walk *w, expr *arg)
{
    if (arg->kind == E_CONDITIONAL) {
        given_note_whose(w, arg->lhs);
        given_note_whose(w, arg->rhs);
        return;
    }
    int whose = GIVEN_NOBODYS;
    const given_handed *handed = NULL;
    if (arg->kind == E_NAME) {
        for (int i = 0; i < w->held.count; i++)
            if (str_eq(w->held.items[i], arg->name)) whose = GIVEN_KNOWN;
        for (int i = 0; !whose && i < w->code->needs.count; i++) {
            const given_need *need = &w->code->needs.items[i];
            if (need->kind == GIVEN_COMPONENT && !need->fixed && str_eq(need->as.name, arg->name)) whose = GIVEN_MINE;
        }
        if (!whose && (handed = given_handed_named(w->code, arg->name)) != NULL) whose = GIVEN_HANDED;
    } else if (given_row_of(w, arg) >= 0 || (arg->kind == E_METHOD && str_eq_c(arg->name, "Get") && arg->args.count == 1 && given_world_of(w, arg))) {
        whose = GIVEN_KNOWN;
    }
    if (!whose) return;
    given_of(arg)->whose = whose;
    if (handed) given_of(arg)->whose_arg = handed->arg;
}

// Where a call has what it passes for its function's own parameter `arg`, or -1 where it leaves that out
static int given_argument(const expr *call, const given_code *to, const int arg)
{
    const str name = to->code->params.items[to->code->given_count + arg].name;
    for (int i = 0; i < call->args.count; i++) {
        const bool named = i < call->arg_names.count && call->arg_names.items[i].len;
        if (named ? str_eq(call->arg_names.items[i], name) : i == arg) return i;
    }
    return -1;
}

// The entity `code` is of, given to it where it has to say whose its own component is: true where that's more than it had
static bool given_add_entity(checker *c, given_code *code, const decl *component, const loc at)
{
    decl *const of = is_transform(c->prog, component) || package_of(component) ? NULL : (decl *)component;
    const type_ref *whose = of ? given_ref(given_text(c, code->code->unit, of, NAME_TYPE), NULL, at) : NULL;
    given_need entity = {.kind = GIVEN_ENTITY, .of = of, .asks = code->code, .at = at, .unit = code->code->unit,
                         .as = {.mode = PARAM_READ, .type_ref = given_ref(str_from("Entity"), whose, at), .name = str_from("purrMe"),
                                .at = at, .type_at = at, .type_qual_at = at, .name_at = at, .given = true, .function_param = true}};
    entity.as.type_name = entity.as.type_ref->text;
    if (code->code->kind == DECL_SYSTEM || given_find(code, &entity)) return false; // (A system's is `this`)
    if (given_named(code, entity.as.name)) entity.as.name = given_name(code, "purrMe");
    else vec_push(code->names, entity.as.name);
    return given_add(code, &entity, at);
}

// ...and whose the component is that it's handed as its parameter `arg`
static bool given_add_owner(checker *c, given_code *code, const int arg, const loc at)
{
    if (given_owner(code, arg)) return false;
    const decl *component = NULL;
    for (int i = 0; i < code->handed.count; i++)
        if (code->handed.items[i].arg == arg) component = code->handed.items[i].of;
    if (!component) return false;
    // Just an Entity where the schedule learns nothing of a component so common, and for a function whose overload takes another
    decl *const of = is_transform(c->prog, component) || package_of(component) || code->overloads.count ? NULL : (decl *)component;
    const type_ref *whose = of ? given_ref(given_text(c, code->code->unit, of, NAME_TYPE), NULL, at) : NULL;
    given_need owner = {.kind = GIVEN_OWNER, .arg = arg, .of = of, .asks = code->code, .at = at, .unit = code->code->unit,
                        .as = {.mode = PARAM_READ, .type_ref = given_ref(str_from("Entity"), whose, at), .name = given_name(code, "purrOf"),
                               .at = at, .type_at = at, .type_qual_at = at, .name_at = at, .given = true, .function_param = true}};
    owner.as.type_name = owner.as.type_ref->text;
    return given_add(code, &owner, at);
}

// What `code` comes to need to say whose the component is that it passes as `arg`
static bool given_pull_whose(checker *c, given_code *code, const expr *arg, const loc at)
{
    if (!arg) return false;
    if (arg->kind == E_CONDITIONAL) {
        const bool more = given_pull_whose(c, code, arg->lhs, at);
        return given_pull_whose(c, code, arg->rhs, at) || more;
    }
    const given_call *is = given_in(arg);
    if (is->whose == GIVEN_HANDED) return given_add_owner(c, code, is->whose_arg, at);
    if (is->whose != GIVEN_MINE) return false;
    for (int i = 0; i < code->needs.count; i++) {
        const given_need *need = &code->needs.items[i];
        if (need->kind == GIVEN_COMPONENT && !need->fixed && str_eq(need->as.name, arg->name)) return given_add_entity(c, code, need->of, at);
    }
    return false;
}

// Whether what `code` passes may be nobody's component
static bool given_is_value(const given_code *code, const expr *arg)
{
    if (!arg) return true;
    if (arg->kind == E_CONDITIONAL) return given_is_value(code, arg->lhs) || given_is_value(code, arg->rhs);
    if (arg->kind == E_DEFAULT) return false; // Of a parameter that nothing reads
    const given_call *is = given_in(arg);
    if (is->whose != GIVEN_HANDED) return is->whose == GIVEN_NOBODYS;
    for (int i = 0; i < code->handed.count; i++)
        if (code->handed.items[i].arg == is->whose_arg) return code->handed.items[i].valued;
    return true;
}

// Which of the components the functions are handed may be nobody's: some call passes one that is, or hands on its own
static void given_settle_values(const given_codes *codes)
{
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < codes->count; i++) {
            const given_code *code = codes->items[i];
            for (int k = 0; k < code->calls.count; k++) {
                const expr *call = code->calls.items[k];
                given_code *to = given_in(call)->callee;
                for (int n = 0; to && n < to->handed.count; n++) {
                    given_handed *handed = &to->handed.items[n];
                    const int at = handed->valued ? -1 : given_argument(call, to, handed->arg);
                    if (handed->valued || !given_is_value(code, at < 0 ? NULL : call->args.items[at])) continue;
                    handed->valued = more = true;
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Reading it

// What the code changes of a component it has: of its entity, or handed to it to change. Another it's handed may be the same
static void given_mine_changed(given_walk *w, const expr *place, const str member)
{
    const decl *of = NULL;
    for (int i = 0; !of && i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_COMPONENT && need->as.mode == PARAM_MUT && str_eq(need->as.name, place->name)) of = need->of;
    }
    const given_handed *handed = of ? NULL : given_handed_named(w->code, place->name);
    if (handed && !handed->in) of = handed->of;
    const given_change change = {of, given_field(of, member)};
    if (of) given_note_change(&w->mine, change);
}

// `from.hp` or `from`, where `name` is `from`: as it is now, where it may have been changed since the code began. `own` and
// `mine` say how many of the walk's changes came before
static bool given_handed_read(given_walk *w, expr *e, expr *name, const str field, const int own, const int mine)
{
    if (!w->code->handed.count || !name || name->kind != E_NAME || w->mode == GIVEN_COLLECT) return false;
    const given_handed *handed = given_handed_named(w->code, name->name);
    if (!handed || !handed->in) return false;
    if (!given_changed_in(&w->own, own, handed->of, field) && !given_changed_in(&w->mine, mine, handed->of, field)) return false;
    const loc at = name->at;
    if (w->mode == GIVEN_ASK) {
        const given_need world = {.kind = GIVEN_WORLD, .asks = w->code->code, .as = {.mode = PARAM_READ, .type_name = str_from("World"), .name = str_from("purrWorld")}};
        const given_need *const had = w->code->needs.items;
        w->found |= given_add_owner(w->c, w->code, handed->arg, at);
        w->found |= given_add(w->code, &world, at);
        given_rows_moved(w, had);
    }
    const given_need *owner = w->mode == GIVEN_WRITE ? given_owner(w->code, handed->arg) : NULL;
    if (!owner) return true;
    const expr *whose = given_new_name(owner->as.name, at);
    expr *now = given_get_again(w, handed->of, given_holder(w, whose, handed->of));
    if (!handed->valued) {
        *name = *now;
        return true;
    }
    expr *was = given_copy(e), *is = given_copy(e), *has = given_world_call(w, "Has", handed->of, given_holder(w, whose, handed->of));
    if (e == name) is = now;
    else is->object = now;
    *e = *given_new(E_CONDITIONAL, at);
    e->cond = has;
    e->lhs = is;
    e->rhs = was;
    return true;
}

// ---------------------------------------------------------------------------
// Passing whose it is

// `value`, worked out before the statement around here: the name it then has
static expr *given_kept(given_walk *w, expr *value)
{
    stmt *kept = given_new_stmt(S_VAR, value->at);
    kept->name = given_name(w->code, "purrWhose");
    kept->name_at = value->at;
    kept->value = NEW(expr);
    *kept->value = *value;
    kept->read = true;
    vec_push(w->before, kept);
    return given_new_name(kept->name, value->at);
}

// The entity in what `call` passes at `place`, for another of its arguments to say too: the same again where that costs
// nothing and says the same, or else worked out once, first, with what is passed before it that changes something
static expr *given_twice(given_walk *w, expr *call, const int place, expr **entity)
{
    if (given_plain(*entity) && !given_moves(call, *entity)) return given_copy(*entity);
    for (int i = 0; i < place; i++) {
        expr *arg = call->args.items[i];
        if (!arg->is_out && !arg->out_local && given_acts(arg) && !given_may_change(w, call, i)) call->args.items[i] = given_kept(w, arg);
    }
    *entity = given_kept(w, *entity);
    return given_copy(*entity);
}

// Whose component `arg` is, which `call` passes at `place`, or NULL where it's nobody's
static expr *given_whose_is(given_walk *w, expr *call, const int place, expr *arg)
{
    if (arg->kind == E_DEFAULT) return given_new(E_DEFAULT, arg->at);
    if (arg->kind == E_CONDITIONAL) {
        expr *lhs = given_whose_is(w, call, place, arg->lhs), *rhs = given_whose_is(w, call, place, arg->rhs);
        if (!lhs && !rhs) return NULL;
        if (lhs && rhs && given_plain(lhs) && given_plain(rhs) && given_same_place(lhs, rhs)) return lhs;
        if (!given_calls_nothing(arg->cond) || given_passed_acts(call)) arg->cond = given_kept(w, arg->cond);
        expr *either = given_new(E_CONDITIONAL, arg->at);
        either->cond = given_copy(arg->cond);
        either->lhs = lhs ? lhs : given_new(E_DEFAULT, arg->at);
        either->rhs = rhs ? rhs : given_new(E_DEFAULT, arg->at);
        return either;
    }
    const int row = given_row_of(w, arg);
    if (row >= 0) {
        expr *entity = given_new(E_MEMBER, arg->at);
        entity->object = given_new_name(w->rows.items[row].name, arg->at);
        entity->member = str_from("entity");
        return entity;
    }
    if (arg->kind == E_METHOD && str_eq_c(arg->name, "Get") && arg->args.count == 1 && given_world_of(w, arg)) {
        const expr *mark = given_marked(arg->args.items[0]);
        return given_twice(w, call, place, mark ? &((expr *)mark)->args.items[0] : &arg->args.items[0]);
    }
    if (arg->kind != E_NAME) return NULL;
    for (int i = w->held.count - 1; i >= 0; i--) {
        if (!str_eq(w->held.items[i], arg->name)) continue;
        const int moved = w->held_moved.items[i];
        if (!w->held_named.items[i].len && given_plain(w->held_at.items[i]) && !(moved && moved <= w->call_moves)) return given_copy(w->held_at.items[i]);
        if (!w->held_named.items[i].len) w->held_named.items[i] = given_name(w->code, "purrWhose"); // The Edit is of that, then
        return given_new_name(w->held_named.items[i], arg->at);
    }
    for (int i = 0; i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i], entity = {.kind = GIVEN_ENTITY};
        if (need->kind != GIVEN_COMPONENT || need->fixed || !str_eq(need->as.name, arg->name)) continue;
        if (w->code->code->kind == DECL_SYSTEM) return given_new(E_THIS, arg->at);
        const given_need *mine = given_find(w->code, &entity);
        return mine ? given_new_name(mine->as.name, arg->at) : NULL;
    }
    const given_handed *handed = given_handed_named(w->code, arg->name);
    const given_need *owner = handed ? given_owner(w->code, handed->arg) : NULL;
    return owner ? given_new_name(owner->as.name, arg->at) : NULL;
}

// What `call` of `to` says for `need`, whose the component is that it passes there
static expr *given_pass_owner(given_walk *w, expr *call, const given_code *to, const given_need *need)
{
    const int at = given_argument(call, to, need->arg);
    expr *whose = at < 0 ? NULL : given_whose_is(w, call, at, call->args.items[at]);
    if (!whose || whose->kind == E_DEFAULT) return given_new(E_DEFAULT, call->at);
    return need->of ? given_as(w, whose, need->of) : whose;
}

// ...and of the component in `F(...) with unit`: the entity the function is of
static expr *given_pass_with(given_walk *w, expr *call, const given_code *to, const given_need *need)
{
    expr *held = given_in(call)->held, *whose = given_whose_is(w, call, 0, held);
    const expr *got = whose ? NULL : given_got_of(w->code, held->name);
    if (got) whose = given_copy(got);
    if (whose) return need->of ? given_as(w, whose, need->of) : whose;
    diag_error_rule(held->at, "'" STR_FMT "' asks for the entity it's of, and whose '" STR_FMT "' is isn't known here", STR_ARG(to->code->name),
               STR_ARG(held->name));
    diag_note("say it: '" STR_FMT "(...) at entity with " STR_FMT "'", STR_ARG(to->code->name), STR_ARG(held->name));
    return given_new(E_DEFAULT, call->at);
}

// The statements `s` needs before it, from the walk's `count`th on, and then `s`
static stmt *given_after(given_walk *w, const int count, stmt *s)
{
    if (w->before.count == count) return s;
    stmt *all = given_new_stmt(S_BLOCK, s->at);
    all->given_several = true;
    for (int i = count; i < w->before.count; i++) vec_push(all->stmts, w->before.items[i]);
    w->before.count = count;
    if (s->kind == S_BLOCK && s->given_several)
        for (int i = 0; i < s->stmts.count; i++) vec_push(all->stmts, s->stmts.items[i]);
    else vec_push(all->stmts, s);
    return all;
}

// ...and the value `e` those before it, in a statement where it's one of several: they leave it in a local
static void given_value_after(given_walk *w, const int count, expr *e)
{
    expr *value = NEW(expr);
    *value = *e;
    stmt *said = given_new_stmt(S_VAR, e->at);
    said->name = given_name(w->code, "purrSaid");
    said->name_at = e->at;
    said->value = value;
    said->read = true;
    stmt *all = given_after(w, count, said);
    all->given_several = false;
    *e = *given_new(E_BLOCK, value->at);
    given_of(e)->gives = w->code->code;
    e->block = all;
    e->lhs = given_new_name(said->name, value->at);
}
