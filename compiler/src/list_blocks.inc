// Included by check.c: a list's methods that take a block.
//
//     if (enemies.Any(one) { return one.hp > 0; }) Fight();
//     List<float> reach = enemies.Select<float>(one, at) { return one.range * at; };
//     int gone = enemies.RemoveAll(one) { return one.hp <= 0; };
//
// Each is the loop a person would write, over the list as it is and in the code it's in: an E_BLOCK, whose statements run
// before the statement it's part of, in its turn there, and whose value is the local they leave the answer in. What
// follows sees plain loops, so nothing is called through a pointer and every loop's own analysis goes for these.
//
// The loop: a foreach, whose element is read where it is. The forms that read the list by its places (Reduce, RemoveAll,
// FindLastIndex, a FindIndex `from` a place) go through it by them, and an element that holds lists is then read where it
// is, as `list[at]`, so that nothing is copied to be asked about.

typedef enum list_form {
    LIST_NO_BLOCK,
    LIST_ANY,        // Whether one passes
    LIST_ALL,        // Whether every one does
    LIST_COUNT,      // How many do
    LIST_FIND_INDEX, // Where the first that does is, or -1
    LIST_FIND_LAST,  // ...the last
    LIST_FIRST,      // The first that does, a T?
    LIST_WHERE,      // Those that do, a list of their own
    LIST_SELECT,     // What the block gives for each, a list
    LIST_FOLD,       // What the block makes of a value and each in turn
    LIST_REDUCE,     // ...from the first element on
    LIST_REMOVE_ALL, // Those that do are taken out, and it gives how many
} list_form;

static const struct {
    const char *name;
    list_form form;
    const char *example;
} list_forms[] = {
    {"Any", LIST_ANY, "items.Any(one) { return one > 0; }"},
    {"All", LIST_ALL, "items.All(one) { return one > 0; }"},
    {"Count", LIST_COUNT, "items.Count(one) { return one > 0; }"},
    {"FindIndex", LIST_FIND_INDEX, "items.FindIndex(one) { return one > 0; }"},
    {"FindLastIndex", LIST_FIND_LAST, "items.FindLastIndex(one) { return one > 0; }"},
    {"First", LIST_FIRST, "items.First(one) { return one > 0; }"},
    {"Where", LIST_WHERE, "items.Where(one) { return one > 0; }"},
    {"Select", LIST_SELECT, "items.Select<int>(one) { return one * 2; }"},
    {"Fold", LIST_FOLD, "items.Fold(0, sum, one) { return sum + one; }"},
    {"Reduce", LIST_REDUCE, "items.Reduce(most, one) { return one > most ? one : most; }"},
    {"RemoveAll", LIST_REMOVE_ALL, "items.RemoveAll(one) { return one <= 0; }"},
};

static int list_form_of(const str name)
{
    for (int i = 0; i < (int)(sizeof list_forms / sizeof list_forms[0]); i++) {
        if (str_eq_c(name, list_forms[i].name)) return i;
    }
    return -1;
}

typedef VEC(stmt *) stmts_of;

// ---- The loop's own code ----

static expr *lb_expr(const expr_kind kind, const loc at)
{
    expr *e = NEW(expr);
    e->kind = kind;
    e->at = at;
    e->spawn_archetype = -1;
    return e;
}

static expr *lb_name(const loc at, const str name)
{
    expr *e = lb_expr(E_NAME, at);
    e->name = name;
    return e;
}

static expr *lb_int(const loc at, const int64_t value)
{
    expr *e = lb_expr(E_INT, at);
    sb digits = {0};
    sb_printf(&digits, "%lld", (long long)value);
    e->text = (str){digits.data, (int)digits.len};
    e->int_value = value;
    return e;
}

static expr *lb_bool(const loc at, const bool value)
{
    expr *e = lb_expr(E_BOOL, at);
    e->bool_value = value;
    return e;
}

static expr *lb_binary(const loc at, const tok_kind op, expr *lhs, expr *rhs)
{
    expr *e = lb_expr(E_BINARY, at);
    e->op = op;
    e->lhs = lhs;
    e->rhs = rhs;
    return e;
}

static expr *lb_not(expr *value)
{
    expr *e = lb_expr(E_UNARY, value->at);
    e->op = T_NOT;
    e->lhs = value;
    return e;
}

static stmt *lb_stmt(const stmt_kind kind, const loc at)
{
    stmt *s = NEW(stmt);
    s->kind = kind;
    s->at = at;
    return s;
}

static stmt *lb_block(const loc at, const stmts_of *held)
{
    stmt *s = lb_stmt(S_BLOCK, at);
    for (int i = 0; i < held->count; i++) vec_push(s->stmts, held->items[i]);
    s->end = at;
    return s;
}

static stmt *lb_set(const loc at, expr *target, expr *value)
{
    stmt *s = lb_stmt(S_ASSIGN, at);
    s->op = T_ASSIGN;
    s->target = target;
    s->value = value;
    return s;
}

static stmt *lb_if(expr *cond, stmt *then_stmt, stmt *else_stmt)
{
    stmt *s = lb_stmt(S_IF, cond->at);
    s->cond = cond;
    s->then_stmt = then_stmt;
    s->else_stmt = else_stmt;
    return s;
}

// A local of the loop's, whose type is known (check_var): the loop's own, or one the game named
static stmt *lb_local(const loc at, const str name, const type t, expr *value)
{
    stmt *s = lb_stmt(S_VAR, at);
    s->name = name;
    s->name_at = at;
    s->type = t;
    s->is_mut = true;
    s->typed = true;
    s->read = true;
    s->value = value;
    return s;
}

static stmt *lb_call(const loc at, expr *list, const char *method, expr *arg)
{
    expr *e = lb_expr(E_METHOD, at);
    e->object = list;
    e->name = str_from(method);
    vec_push(e->args, arg);
    stmt *s = lb_stmt(S_EXPR, at);
    s->value = e;
    return s;
}

static expr *lb_count(const loc at, expr *list)
{
    expr *e = lb_expr(E_MEMBER, at);
    e->object = list;
    e->member = str_from("count");
    return e;
}

// What reaches the list again, as nothing in it runs again: names, fields and the indexes that are locals of their own
static expr *lb_copy(const expr *e)
{
    if (!e) return NULL;
    expr *same = NEW(expr);
    *same = *e;
    same->object = lb_copy(e->object);
    same->lhs = lb_copy(e->lhs);
    return same;
}

static expr *lb_at(const loc at, const expr *list, const str place)
{
    expr *e = lb_expr(E_INDEX, at);
    e->object = lb_copy(list);
    e->lhs = lb_name(at, place);
    return e;
}

// Where a loop over `list`'s places starts: at the last one down, at the second for a Reduce, which has the first
static expr *lb_first(const loc at, const list_form form, const expr *list)
{
    if (form == LIST_FIND_LAST) return lb_binary(at, T_MINUS, lb_count(at, lb_copy(list)), lb_int(at, 1));
    return lb_int(at, form == LIST_REDUCE ? 1 : 0);
}

// ---- The block's own code ----
// It gives its value with `return`, on every path, and the loop goes on from there: what comes after an `if` that returned
// goes in its else, and past a loop or a switch that may have, in an `if`.

typedef struct lb_flow {
    checker *c;
    str said;     // The local that takes what the block returns
    str returned; // ...and the one that says it did, where a path has to ask
    bool asks;
} lb_flow;

static bool lb_returns(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_RETURN) return true;
    for (int i = 0; i < s->stmts.count; i++) {
        if (lb_returns(s->stmts.items[i])) return true;
    }
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            if (lb_returns(s->cases.items[i].body.items[k])) return true;
        }
    }
    return lb_returns(s->then_stmt) || lb_returns(s->else_stmt);
}

// A `break` or a `continue` that would leave the loop the block becomes, which the block doesn't know of
static const stmt *lb_leaves(const stmt *s, const bool in_loop, const bool in_switch)
{
    if (!s) return NULL;
    if (s->kind == S_BREAK) return in_loop || in_switch ? NULL : s;
    if (s->kind == S_CONTINUE) return in_loop ? NULL : s;
    const bool loop = in_loop || s->kind == S_WHILE || s->kind == S_FOR || s->kind == S_FOREACH || s->kind == S_PARALLEL;
    const stmt *found = NULL;
    for (int i = 0; i < s->stmts.count && !found; i++) found = lb_leaves(s->stmts.items[i], loop, in_switch);
    for (int i = 0; i < s->cases.count && !found; i++) {
        for (int k = 0; k < s->cases.items[i].body.count && !found; k++) found = lb_leaves(s->cases.items[i].body.items[k], loop, true);
    }
    if (!found) found = lb_leaves(s->then_stmt, loop, in_switch);
    return found ? found : lb_leaves(s->else_stmt, loop, in_switch);
}

static void lb_run(lb_flow *f, stmt *const *items, int count, stmts_of *out);

static stmt *lb_run_one(lb_flow *f, stmt *s, stmt *const *rest, const int count)
{
    stmts_of all = {0}, out = {0};
    if (s && s->kind == S_BLOCK) {
        if (!count) {
            for (int i = 0; i < s->stmts.count; i++) vec_push(all, s->stmts.items[i]);
        } else {
            vec_push(all, s); // (its names are its own)
        }
    } else if (s) {
        vec_push(all, s);
    }
    for (int i = 0; i < count; i++) vec_push(all, rest[i]);
    lb_run(f, all.items, all.count, &out);
    return lb_block(s ? s->at : rest[0]->at, &out);
}

static expr *lb_not_returned(lb_flow *f, const loc at)
{
    f->asks = true;
    return lb_not(lb_name(at, f->returned));
}

static void lb_run(lb_flow *f, stmt *const *items, const int count, stmts_of *out)
{
    for (int i = 0; i < count; i++) {
        stmt *s = items[i];
        stmt *const *rest = items + i + 1;
        const int left = count - i - 1;
        if (!lb_returns(s)) {
            vec_push(*out, s);
            continue;
        }
        if (s->kind == S_RETURN) { // What's after it never runs
            if (!s->value) {
                diag_error_purr(s->at, "this 'return' needs the block's value");
                return;
            }
            if (s->value->kind != E_NAME || !str_eq(s->value->name, f->said)) vec_push(*out, lb_set(s->at, lb_name(s->at, f->said), s->value));
            if (f->asks) vec_push(*out, lb_set(s->at, lb_name(s->at, f->returned), lb_bool(s->at, true)));
            return;
        }
        if (s->kind == S_IF && (always_returns(s->then_stmt) || (s->else_stmt && always_returns(s->else_stmt)))) {
            const bool first = always_returns(s->then_stmt);
            stmt *then_stmt = lb_run_one(f, s->then_stmt, rest, first ? 0 : left);
            stmt *else_stmt = !s->else_stmt && !(first && left) ? NULL : lb_run_one(f, s->else_stmt, rest, first ? left : 0);
            s->then_stmt = then_stmt;
            s->else_stmt = else_stmt;
            vec_push(*out, s);
            return;
        }
        if (s->kind == S_BLOCK && always_returns(s)) {
            vec_push(*out, lb_run_one(f, s, NULL, 0));
            return;
        }
        // It may have returned, or not
        f->asks = true;
        if (s->kind == S_BLOCK) {
            s = lb_run_one(f, s, NULL, 0);
        } else {
            for (int k = 0; k < s->cases.count; k++) {
                stmts_of arm = {0};
                switch_case *section = &s->cases.items[k];
                lb_run(f, section->body.items, section->body.count, &arm);
                // (a return ended the arm, and now a break has to)
                if (arm.count && arm.items[arm.count - 1]->kind != S_BREAK) vec_push(arm, lb_stmt(S_BREAK, arm.items[arm.count - 1]->at));
                section->body.count = 0;
                for (int n = 0; n < arm.count; n++) vec_push(section->body, arm.items[n]);
            }
            if (s->then_stmt) s->then_stmt = lb_run_one(f, s->then_stmt, NULL, 0);
            if (s->else_stmt) s->else_stmt = lb_run_one(f, s->else_stmt, NULL, 0);
            if (s->kind == S_WHILE || s->kind == S_FOR || s->kind == S_FOREACH) {
                vec_push(s->then_stmt->stmts, lb_if(lb_name(s->at, f->returned), lb_stmt(S_BREAK, s->at), NULL));
            }
        }
        vec_push(*out, s);
        if (left) vec_push(*out, lb_if(lb_not_returned(f, rest[0]->at), lb_run_one(f, NULL, rest, left), NULL));
        return;
    }
}

// Whether `e` reads `name` once something it called may have changed what's there, or in a block of its own. `called`:
// whether anything ran before it
static bool lb_reads_late(const expr *e, const str name, bool *called)
{
    if (!e) return false;
    if (e->block || e->lambda || e->kind == E_AWAIT) return true;
    if (e->kind == E_NAME) return *called && str_eq(e->name, name);
    if (lb_reads_late(e->cond, name, called) || lb_reads_late(e->object, name, called) || lb_reads_late(e->lhs, name, called) || lb_reads_late(e->rhs, name, called)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (lb_reads_late(e->args.items[i], name, called)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (lb_reads_late(e->inits.items[i].value, name, called)) return true;
    }
    if (e->kind == E_CALL || (e->kind == E_METHOD && !(e->object->kind == E_NAME && str_eq_c(e->object->name, "Math")))) *called = true;
    return false;
}

// Whether a struct needs no copy for the block: it's one `return`, whose reads all come before anything can change the list
static bool lb_reads_in_place(const type element, const stmt *block, const str name)
{
    bool called = false;
    return element.kind == TY_STRUCT && block->stmts.count == 1 && block->stmts.items[0]->kind == S_RETURN && !lb_reads_late(block->stmts.items[0]->value, name, &called);
}

// The block's element read where it is, `list[at]`: its name replaced by that, which has the name too, as what the block
// can't change (check_writable)
static void lb_in_place(expr *e, const str name, const expr *place);

static void lb_taken(const loc at, const str name, const str other)
{
    if (str_eq(name, other)) diag_error_purr(at, "'" STR_FMT "' is already declared", STR_ARG(name));
}

static void lb_in_place_stmt(stmt *s, const str name, const expr *place)
{
    if (!s) return;
    lb_taken(s->name_at, name, s->name);
    for (int i = 0; i < s->stmts.count; i++) lb_in_place_stmt(s->stmts.items[i], name, place);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) lb_in_place(s->cases.items[i].labels.items[k], name, place);
        for (int k = 0; k < s->cases.items[i].body.count; k++) lb_in_place_stmt(s->cases.items[i].body.items[k], name, place);
    }
    lb_in_place(s->cond, name, place);
    lb_in_place(s->value, name, place);
    lb_in_place(s->target, name, place);
    lb_in_place(s->by, name, place);
    lb_in_place(s->offset, name, place);
    lb_in_place_stmt(s->init, name, place);
    lb_in_place_stmt(s->step, name, place);
    lb_in_place_stmt(s->then_stmt, name, place);
    lb_in_place_stmt(s->else_stmt, name, place);
}

static void lb_in_place(expr *e, const str name, const expr *place)
{
    if (!e) return;
    if (e->kind == E_NAME) {
        if (!str_eq(e->name, name)) return;
        const loc at = e->at;
        *e = *lb_copy(place);
        e->at = at;
        e->name = name;
        return;
    }
    lb_in_place(e->object, name, place);
    lb_in_place(e->lhs, name, place);
    lb_in_place(e->rhs, name, place);
    lb_in_place(e->cond, name, place);
    lb_in_place(e->lambda_body, name, place);
    lb_in_place(e->priority_arg, name, place);
    for (int i = 0; i < e->args.count; i++) {
        if (e->block && e->args.items[i]->kind == E_NAME) lb_taken(e->args.items[i]->at, name, e->args.items[i]->name); // Another block's element
        lb_in_place(e->args.items[i], name, place);
    }
    for (int i = 0; i < e->inits.count; i++) lb_in_place(e->inits.items[i].value, name, place);
    lb_in_place_stmt(e->block, name, place);
    if (e->kind == E_STEP) lb_in_place_stmt(e->step, name, place);
}

// ---- The forms ----

static void lb_usage(const loc at, const int form, const char *wrong)
{
    diag_error_purr(at, "%s %s", list_forms[form].name, wrong);
    diag_note("write it like '%s'", list_forms[form].example);
}

// A list in an object of the match's: that object, by a name of its own. The block can put another where it was, and goes on
// with the one it began with
static expr *lb_held_object(const expr *list, stmts_of *before, const int depth)
{
    expr *const held = lb_copy(list), *part = held;
    while ((part->kind == E_MEMBER || part->kind == E_INDEX) && !is_kept(part->object->type)) part = part->object;
    if (part->kind != E_MEMBER && part->kind != E_INDEX) return NULL;
    expr *const object = part->object;
    if (object->kind == E_NAME && object->bind == BIND_LOCAL && !object->local->is_mut) return held;
    sb name = {0};
    sb_printf(&name, "purr_list%d", depth);
    const str kept = {name.data, (int)name.len};
    object->prechecked = true;
    stmt *const local = lb_local(object->at, kept, object->type, object);
    local->is_mut = false;
    vec_push(*before, local);
    part->object = lb_name(object->at, kept);
    part->object->bind = BIND_LOCAL;
    part->object->local = local;
    part->object->type = local->type;
    part->object->prechecked = true;
    return held;
}

// The list as what's read again each round: each index on the way to it worked out once, and one that's no variable kept
static expr *lb_held(const checker *c, expr *list, stmts_of *before, const int depth, const bool written)
{
    if (list->bind == BIND_CONST || list->bind == BIND_ASSET) return lb_copy(list);
    expr *const object = c->prog->objects && !copies_objects(c) ? lb_held_object(list, before, depth) : NULL;
    if (object) return object;
    bool place = true;
    const expr *root = list;
    for (; root->kind == E_MEMBER || root->kind == E_INDEX; root = root->object) {
        if (root->kind == E_MEMBER && (root->property || root->data_field || !root->field)) place = false;
    }
    const bool named = root->kind == E_NAME && (root->bind == BIND_LOCAL || root->bind == BIND_PARAM || root->bind == BIND_FIELD);
    if (!place || !(named || root->kind == E_THIS)) {
        sb name = {0};
        sb_printf(&name, "purr_list%d", depth);
        const str held = {name.data, (int)name.len};
        stmt *local = lb_local(list->at, held, list->type, list);
        local->is_mut = written; // (one that's only read is no copy where it's a place already)
        vec_push(*before, local);
        return lb_name(list->at, held);
    }
    expr *held = lb_copy(list);
    int indexes = 0;
    for (expr *part = held; part->kind == E_MEMBER || part->kind == E_INDEX; part = part->object) {
        if (part->kind != E_INDEX || part->lhs->kind == E_INT || (part->lhs->kind == E_NAME && part->lhs->bind == BIND_LOCAL && !part->lhs->local->is_mut)) continue;
        sb name = {0};
        sb_printf(&name, "purr_at%d_%d", depth, ++indexes);
        const str kept = {name.data, (int)name.len};
        part->lhs->prechecked = true;
        stmt *local = lb_local(part->lhs->at, kept, part->lhs->type, part->lhs);
        local->is_mut = false;
        stmts_of first = {0}; // (the outer index runs first)
        vec_push(first, local);
        for (int i = 0; i < before->count; i++) vec_push(first, before->items[i]);
        *before = first;
        // Named already: the path it's in is checked, and isn't gone through again
        part->lhs = lb_name(local->at, kept);
        part->lhs->bind = BIND_LOCAL;
        part->lhs->local = local;
        part->lhs->type = local->type;
        part->lhs->prechecked = true;
    }
    return held;
}

// Whether working `e` out runs nothing: a number, a name, a field of one, a sum of those
static bool lb_runs_nothing(const expr *e)
{
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_NAME: case E_THIS: case E_DEFAULT: case E_NULL: return true;
    case E_MEMBER: return !e->property && lb_runs_nothing(e->object);
    case E_UNARY: return lb_runs_nothing(e->lhs);
    case E_BINARY: return lb_runs_nothing(e->lhs) && lb_runs_nothing(e->rhs);
    default: return false;
    }
}

static type check_list_block(checker *c, expr *e, const type list, const int which)
{
    const list_form form = list_forms[which].form;
    const type element = list_element(list);
    const loc at = e->at;
    const int depth = ++c->list_blocks;
    type gives = T_ERR;
    expr *from = NULL, *over_count = NULL; // FindIndex's `from: 3`, and `count: 5` after it
    for (int last = e->arg_names.count - 1; last >= 0 && (form == LIST_FIND_INDEX || form == LIST_FIND_LAST); last--) {
        if (!over_count && !from && str_eq_c(e->arg_names.items[last], "count")) over_count = e->args.items[last];
        else if (!from && str_eq_c(e->arg_names.items[last], "from")) from = e->args.items[last];
        else break;
        e->args.count = e->arg_names.count = last;
    }
    if (over_count && !from) {
        diag_error_purr(over_count->at, "%s's 'count' goes with a 'from'", list_forms[which].name);
        diag_note("write it like 'items.%s(one, from: 3, count: 5) { return one > 0; }'", list_forms[which].name);
        c->list_blocks--;
        return T_ERR;
    }
    e->names_taken = true;
    const int names_from = form == LIST_FOLD ? 1 : 0, least = form == LIST_FOLD ? 3 : form == LIST_REDUCE ? 2 : 1;
    bool named = e->args.count >= least && e->args.count <= least + 1;
    for (int i = names_from; i < e->args.count && named; i++) named = e->args.items[i]->kind == E_NAME;
    if (!e->block || !named) {
        for (int i = 0; i < e->args.count; i++) {
            if (e->args.items[i]->kind != E_NAME) check_expr(c, e->args.items[i]);
        }
        lb_usage(at, which, form == LIST_FOLD ? "needs a value to start from, names for what it has so far and for each element, and a block"
                          : form == LIST_REDUCE ? "needs names for what it has so far and for each element, and a block"
                                                : "needs a name for each element, and a block");
        c->list_blocks--;
        return T_ERR;
    }
    const stmt *leaves = lb_leaves(e->block, false, false);
    if (leaves) diag_error_rule(leaves->at, "'%s' can't leave %s's block. End it with 'return'", leaves->kind == S_BREAK ? "break" : "continue", list_forms[which].name);
    if (!leaves && !always_returns(e->block)) {
        diag_error_purr(e->block->at, "%s's block doesn't return a value on every path", list_forms[which].name);
        diag_note("write it like '%s'", list_forms[which].example);
        leaves = e->block;
    }
    if (leaves) {
        c->list_blocks--;
        return T_ERR;
    }

    if (form == LIST_REMOVE_ALL) {
        decl *changer = NEW(decl);
        changer->name = str_from("List.RemoveAll");
        const int before = diag_error_count();
        if (element_in_place(c, e->object)) check_writable(c, e->object, changer, NULL);
        if (diag_error_count() != before) {
            c->list_blocks--;
            return T_ERR;
        }
        if (list.decl && builds(c->prog)) list.decl->resized = true; // Generated C has its helper
    }
    e->object->prechecked = true;
    push_scope(c);
    const int waits = c->awaits;
    stmts_of all = {0}, round = {0}, run = {0};
    sb answer_text = {0}, place_text = {0}, said_text = {0}, returned_text = {0}, kept_text = {0};
    sb_printf(&answer_text, "purr_%s%d", list_forms[which].name, depth);
    sb_printf(&place_text, "purr_block_at%d", depth);
    sb_printf(&said_text, "purr_said%d", depth);
    sb_printf(&returned_text, "purr_returned%d", depth);
    sb_printf(&kept_text, "purr_kept%d", depth);
    const str place = {place_text.data, (int)place_text.len}, kept = {kept_text.data, (int)kept_text.len};
    str answer = {answer_text.data, (int)answer_text.len};
    const expr *one = e->args.items[least - 1];
    const expr *index = e->args.count > least ? e->args.items[least] : NULL;
    const bool places = form == LIST_REDUCE || form == LIST_REMOVE_ALL || form == LIST_FIND_INDEX || form == LIST_FIND_LAST || from;
    const bool counts = places || index;
    // (Next().Fold(More(), ...) runs Next first, as its loop, which is below what it starts from, wouldn't)
    // (and a list that waits is there before the answer is, whose name a list method in it may have too: a wait keeps one of a name)
    const bool begins = expr_waits(e->object) || (form == LIST_FOLD && !lb_runs_nothing(e->args.items[0]));
    expr *over = places || begins ? lb_held(c, e->object, &all, depth, form == LIST_REMOVE_ALL) : e->object;

    // The answer, before the first element
    type said = T_BOOL_;
    if (form == LIST_SELECT || form == LIST_FOLD) {
        if (e->type_args.count == 1) gives = resolve_type(c, e->type_args.items[0], PLACE_LOCAL, e->type_arg_qual_at);
        else if (form == LIST_FOLD) {
            gives = check_expr(c, e->args.items[0]);
            e->args.items[0]->prechecked = true;
        }
        else diag_error_purr(at, "Select needs the type of what its block returns: 'items.Select<int>(one) { ... }'");
        if (gives.kind == TY_ERROR) {
            pop_scope(c);
            c->list_blocks--;
            return T_ERR;
        }
    }
    switch (form) {
    case LIST_ANY: gives = T_BOOL_; vec_push(all, lb_local(at, answer, gives, lb_bool(at, false))); break;
    case LIST_ALL: gives = T_BOOL_; vec_push(all, lb_local(at, answer, gives, lb_bool(at, true))); break;
    case LIST_COUNT: gives = T_INT_; vec_push(all, lb_local(at, answer, gives, lb_int(at, 0))); break;
    case LIST_FIND_INDEX:
    case LIST_FIND_LAST: {
        expr *none = lb_expr(E_UNARY, at);
        none->op = T_MINUS;
        none->lhs = lb_int(at, 1);
        gives = T_INT_;
        vec_push(all, lb_local(at, answer, gives, none));
        break;
    }
    case LIST_FIRST:
        gives = optional_type(c, element, at);
        vec_push(all, lb_local(at, answer, gives, lb_expr(E_NULL, at)));
        break;
    case LIST_WHERE:
        gives = list;
        vec_push(all, lb_local(at, answer, gives, lb_expr(E_LIST, at)));
        break;
    case LIST_SELECT:
        said = c->prog->objects ? kept_here(c, gives, PLACE_LOCAL, at) : gives;
        gives = list_of(c->prog, said);
        vec_push(all, lb_local(at, answer, gives, lb_expr(E_LIST, at)));
        break;
    case LIST_FOLD:
        said = gives = kept_here(c, gives, PLACE_LOCAL, at);
        answer = e->args.items[1]->name; // The game's own name for it, which the block reads
        vec_push(all, lb_local(e->args.items[1]->at, answer, gives, e->args.items[0]));
        break;
    case LIST_REDUCE:
        gives = said = element;
        answer = e->args.items[0]->name;
        {
            expr *first = lb_expr(E_INDEX, at);
            first->object = lb_copy(over);
            first->lhs = lb_int(at, 0);
            vec_push(all, lb_local(e->args.items[0]->at, answer, gives, first));
        }
        break;
    case LIST_REMOVE_ALL:
        gives = T_INT_;
        vec_push(all, lb_local(at, kept, gives, lb_int(at, 0)));
        break;
    case LIST_NO_BLOCK: break;
    }
    for (int i = names_from; i < e->args.count; i++) {
        const expr *own_name = e->args.items[i];
        if (own_name == one && !places) continue; // (the foreach says it)
        check_reserved(own_name->name, own_name->at);
        if (find_local(c, own_name->name) || find_param(c, own_name->name)) {
            diag_error_purr(own_name->at, "'" STR_FMT "' is already declared", STR_ARG(own_name->name));
        }
    }

    // Each round: the element, its place, what the block says, and what that does
    const bool in_place = places && (holds_list(element) || lb_reads_in_place(element, e->block, one->name));
    if (places && !in_place) {
        stmt *local = lb_local(one->at, one->name, element, lb_at(one->at, over, place));
        local->is_mut = false;
        vec_push(round, local);
    }
    if (counts && !places) {
        vec_push(all, lb_local(at, place, T_INT_, lb_int(at, -1)));
        vec_push(round, lb_set(at, lb_name(at, place), lb_binary(at, T_PLUS, lb_name(at, place), lb_int(at, 1))));
    }
    if (index) {
        stmt *local = lb_local(index->at, index->name, T_INT_, lb_name(index->at, place));
        local->is_mut = false;
        vec_push(round, local);
    }
    if (in_place) lb_in_place_stmt(e->block, one->name, lb_at(one->at, over, place));
    // `{ ...; return value; }`, as most are: the value itself, where it goes
    stmts_of own = {0};
    for (int i = 0; i < e->block->stmts.count; i++) vec_push(own, e->block->stmts.items[i]);
    const bool folds = form == LIST_FOLD || form == LIST_REDUCE;
    bool plain = own.count > 0 && own.items[own.count - 1]->kind == S_RETURN && own.items[own.count - 1]->value;
    for (int i = 0; i + 1 < own.count && plain; i++) plain = !lb_returns(own.items[i]);
    expr *value;
    if (plain) {
        for (int i = 0; i + 1 < own.count; i++) vec_push(round, own.items[i]);
        value = own.items[own.count - 1]->value;
        if (folds && value->kind == E_NAME && str_eq(value->name, answer)) value = NULL;
    } else {
        lb_flow f = {.c = c, .said = folds ? answer : (str){said_text.data, (int)said_text.len}, .returned = {returned_text.data, (int)returned_text.len}};
        lb_run(&f, own.items, own.count, &run);
        if (f.asks) vec_push(round, lb_local(at, f.returned, T_BOOL_, lb_bool(at, false)));
        if (!folds) vec_push(round, lb_local(e->block->at, f.said, said, lb_expr(E_DEFAULT, at)));
        for (int i = 0; i < run.count; i++) vec_push(round, run.items[i]);
        value = folds ? NULL : lb_name(at, f.said);
    }
    const loc v = value ? value->at : at;
    stmts_of then = {0};
    expr *item = in_place ? lb_at(at, over, place) : lb_name(at, one->name);
    switch (form) {
    case LIST_ANY:
    case LIST_ALL:
    case LIST_FIND_INDEX:
    case LIST_FIND_LAST:
    case LIST_FIRST:
        vec_push(then, lb_set(v, lb_name(v, answer), form == LIST_ANY ? lb_bool(v, true) : form == LIST_ALL ? lb_bool(v, false)
                                                   : form == LIST_FIRST ? item : lb_name(v, place)));
        vec_push(then, lb_stmt(S_BREAK, v));
        vec_push(round, lb_if(form == LIST_ALL ? lb_not(value) : value, lb_block(v, &then), NULL));
        break;
    case LIST_COUNT:
        vec_push(round, lb_if(value, lb_set(v, lb_name(v, answer), lb_binary(v, T_PLUS, lb_name(v, answer), lb_int(v, 1))), NULL));
        break;
    case LIST_WHERE: vec_push(round, lb_if(value, lb_call(v, lb_name(v, answer), "Add", item), NULL)); break;
    case LIST_SELECT: vec_push(round, lb_call(v, lb_name(v, answer), "Add", value)); break;
    case LIST_FOLD:
    case LIST_REDUCE:
        if (value) vec_push(round, lb_set(v, lb_name(v, answer), value));
        break;
    case LIST_REMOVE_ALL: // What stays moves down to the place after the last that did
        vec_push(then, lb_if(lb_binary(v, T_NE, lb_name(v, kept), lb_name(v, place)), lb_set(v, lb_at(v, over, kept), lb_at(v, over, place)), NULL));
        vec_push(then, lb_set(v, lb_name(v, kept), lb_binary(v, T_PLUS, lb_name(v, kept), lb_int(v, 1))));
        vec_push(round, lb_if(lb_not(value), lb_block(v, &then), NULL));
        break;
    case LIST_NO_BLOCK: break;
    }

    // The loop
    stmt *loop;
    if (places) {
        const bool down = form == LIST_FIND_LAST;
        loop = lb_stmt(S_FOR, at);
        expr *start = lb_first(at, form, over);
        sb from_text = {0}, end_text = {0};
        sb_printf(&from_text, "purr_from%d", depth);
        sb_printf(&end_text, "purr_block_end%d", depth);
        const str begins = {from_text.data, (int)from_text.len}, ends = {end_text.data, (int)end_text.len};
        if (from && !down && !over_count && from->kind == E_INT) start = from; // (a number written is 0 or more)
        else if (from) { // A place outside the list is its nearest end
            stmt *local = lb_local(from->at, begins, T_INT_, from);
            local->is_mut = false;
            vec_push(all, local);
            if (over_count) { // The place the `count` ends before
                stmt *end = lb_local(over_count->at, ends, T_INT_, lb_binary(over_count->at, down ? T_MINUS : T_PLUS, lb_name(from->at, begins), over_count));
                end->is_mut = false;
                vec_push(all, end);
            }
            start = lb_expr(E_CONDITIONAL, from->at);
            start->cond = lb_binary(from->at, down ? T_LT : T_GT, lb_name(from->at, begins), lb_first(from->at, form, over));
            start->lhs = lb_name(from->at, begins);
            start->rhs = lb_first(from->at, form, over);
        }
        loop->init = lb_local(at, place, T_INT_, start);
        loop->init->loop_var = true;
        loop->cond = down ? lb_binary(at, T_GE, lb_name(at, place), lb_int(at, 0))
                          : lb_binary(at, T_LT, lb_name(at, place), lb_count(at, lb_copy(over)));
        if (over_count) loop->cond = lb_binary(at, T_AND, loop->cond, lb_binary(at, down ? T_GT : T_LT, lb_name(at, place), lb_name(at, ends)));
        loop->step = lb_set(at, lb_name(at, place), lb_int(at, 1));
        loop->step->op = down ? T_MINUS_ASSIGN : T_PLUS_ASSIGN;
    } else {
        loop = lb_stmt(S_FOREACH, one->at); // (Each local is somewhere else: what it keeps is told by where, objects.h)
        loop->name = one->name;
        loop->name_at = one->at;
        loop->value = over;
    }
    loop->then_stmt = lb_block(at, &round);
    vec_push(all, loop);
    if (form == LIST_REMOVE_ALL) {
        vec_push(all, lb_local(at, answer, gives, lb_binary(at, T_MINUS, lb_count(at, lb_copy(over)), lb_name(at, kept))));
        vec_push(all, lb_call(at, lb_copy(over), "Resize", lb_name(at, kept)));
    }

    const int errors = diag_error_count();
    for (int i = 0; i < all.count; i++) check_stmt(c, all.items[i]);
    expr *result = lb_name(at, answer);
    check_expr_any(c, result);
    if (c->awaits != waits && diag_error_count() == errors) {
        diag_error_rule(e->block->at, "%s's block can't wait", list_forms[which].name);
        diag_note("loop over the list with 'foreach', which can");
    }
    pop_scope(c);
    c->list_blocks--;
    e->kind = E_BLOCK;
    e->end = (loc){e->block->end.line, e->block->end.col + 1, e->block->end.file};
    e->call = CALL_NONE;
    e->object = NULL;
    e->args.count = e->arg_names.count = 0;
    e->type_args.count = 0;
    e->block = lb_block(at, &all);
    e->lhs = result;
    return diag_error_count() == errors ? gives : T_ERR;
}

// The checked expression `e`, a list, a map or an array nobody has a name for yet, whose elements are plain values: the
// same with each an object in a store, as the type `want` has it (objects_check.inc)
static type made_again(checker *c, expr *e, const type want)
{
    const loc at = e->at;
    const type plain = e->type;
    const int depth = ++c->list_blocks;
    sb was_text = {0}, now_text = {0}, one_text = {0};
    sb_printf(&was_text, "purr_was%d", depth);
    sb_printf(&now_text, "purr_now%d", depth);
    sb_printf(&one_text, "purr_one%d", depth);
    const str was = str_from(was_text.data), now = str_from(now_text.data), one = str_from(one_text.data);
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    held->prechecked = true;
    stmts_of all = {0}, round = {0};
    vec_push(all, lb_local(at, was, plain, held));
    all.items[0]->opens = !holds_objects(want);
    vec_push(all, lb_local(at, now, want, lb_expr(E_DEFAULT, at)));
    stmt *loop;
    if (plain.kind == TY_ARRAY) {
        loop = lb_stmt(S_FOR, at);
        loop->init = lb_local(at, one, T_INT_, lb_int(at, 0));
        loop->init->loop_var = true;
        loop->cond = lb_binary(at, T_LT, lb_name(at, one), lb_int(at, plain.decl->array_length));
        loop->step = lb_set(at, lb_name(at, one), lb_int(at, 1));
        loop->step->op = T_PLUS_ASSIGN;
        expr *value = lb_at(at, lb_name(at, was), one);
        value->taken = true;
        vec_push(round, lb_set(at, lb_at(at, lb_name(at, now), one), value));
    } else {
        loop = lb_stmt(S_FOREACH, at);
        loop->name = one;
        loop->name_at = at;
        loop->typed = loop->names_same = true; // (Its name is no developer's)
        loop->value = lb_name(at, was);
        expr *value = lb_name(at, one);
        if (plain.kind == TY_MAP) {
            expr *key = lb_expr(E_MEMBER, at), *part = lb_expr(E_MEMBER, at), *place = lb_expr(E_INDEX, at);
            key->object = lb_name(at, one);
            key->member = str_from("key");
            part->object = value;
            part->member = str_from("value");
            part->taken = true;
            place->object = lb_name(at, now);
            place->lhs = key;
            vec_push(round, lb_set(at, place, part));
        } else {
            value->taken = true;
            vec_push(round, lb_call(at, lb_name(at, now), "Add", value));
        }
    }
    loop->then_stmt = lb_block(at, &round);
    vec_push(all, loop);
    push_scope(c);
    const int errors = diag_error_count();
    for (int i = 0; i < all.count; i++) check_stmt(c, all.items[i]);
    expr *result = lb_name(at, now);
    check_expr_any(c, result);
    pop_scope(c);
    c->list_blocks--;
    memset(e, 0, sizeof *e);
    *e = *lb_expr(E_BLOCK, at);
    e->end = held->end;
    e->block = lb_block(at, &all);
    given_take_outs(held, e->block); // (The code after the line names them)
    e->lhs = result;
    e->prechecked = true;
    return e->type = diag_error_count() == errors ? want : T_ERR;
}

// The code after `block` still names the variables that the lines it has now declare, `(Next(out var at) ? mine : more)[at]`
static void take_outs(stmt *const *lines, const int count, stmt *block)
{
    for (int i = 0; i < count; i++) {
        given_take_outs(lines[i]->target, block);
        given_take_outs(lines[i]->value, block);
    }
}

// `purr_value { ...; return count; }`: a front end's own lines, where what they leave is read. They run in their turn in
// the line, as a list method's loop does, so a front end never asks what may run before what. The `return` is the last.
static type check_value_block(checker *c, expr *e)
{
    stmt *last = e->block->stmts.count ? e->block->stmts.items[e->block->stmts.count - 1] : NULL;
    if (!last || last->kind != S_RETURN || !last->value) {
        diag_error_purr(e->at, "a 'purr_value' ends with the 'return' of its value");
        e->lhs = lb_expr(E_DEFAULT, e->at);
        return T_ERR;
    }
    e->lhs = last->value;
    e->own_lines = true;
    e->block->stmts.count--;
    const int unused = c->unused.count;
    push_scope(c);
    for (int i = 0; i < e->block->stmts.count; i++) check_stmt(c, e->block->stmts.items[i]);
    const type gives = check_expr(c, e->lhs);
    pop_scope(c);
    take_outs(e->block->stmts.items, e->block->stmts.count, e->block);
    given_take_outs(e->lhs, e->block);
    declare_given_outs(c, e->block);
    c->unused.count = unused; // A local of these lines that nothing reads is none the developer could take out
    return gives;
}
