// Post-check analysis for `shared struct` declarations: assigns store indices
// and records which shared stores each system, handler, function, or method
// reads, writes fields of, allocates in, or retains/releases references to.

// The program analyzed, and every store it has
static const program *shared_prog;
static comp_mask shared_every;

static comp_mask shared_type_mask_of(const type t, type_walk *been)
{
    if (!t.decl) return mask_none();
    if (t.kind == TY_STRUCT && t.decl->is_shared) return t.decl->shared_index >= 0 ? mask_bit(t.decl->shared_index) : mask_none();
    switch (t.kind) {
    case TY_LIST: case TY_ARRAY: case TY_SET: case TY_OPTIONAL: case TY_MAP: case TY_FAILABLE: case TY_GRID:
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: break;
    default: return mask_none();
    }
    comp_mask m = mask_none();
    if (!type_walk_new(been, t.decl)) return m;
    const int count = t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_SET || t.kind == TY_OPTIONAL ? 1 : t.kind == TY_MAP ? 2 : INT_MAX;
    for (int i = 0; i < t.decl->fields.count && i < count; i++) m = mask_or(m, shared_type_mask_of(t.decl->fields.items[i].type, been));
    return m;
}

static comp_mask shared_type_mask(const type t)
{
    type_walk been = {0};
    return shared_type_mask_of(t, &been);
}

comp_mask shared_decl_fields_mask(const decl *d)
{
    comp_mask m = mask_none();
    if (!d) return m;
    for (int i = 0; i < d->fields.count; i++) {
        m = mask_or(m, shared_type_mask(d->fields.items[i].type));
    }
    return m;
}

// Walks from `e` up through E_MEMBER/E_INDEX to see if it traverses a shared struct field.
// Returns the outermost (closest to target) shared struct decl whose field is accessed, or NULL.
static const decl *shared_member_owner(const decl *fn, const expr *e)
{
    for (; e && (e->kind == E_MEMBER || e->kind == E_INDEX); e = e->object) {
        if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
            && e->object->type.decl && e->object->type.decl->is_shared) {
            return e->object->type.decl;
        }
    }
    if (e && e->kind == E_NAME && e->bind == BIND_FIELD && fn && fn->owner && fn->owner->is_shared) {
        return fn->owner;
    }
    return NULL;
}

// Whether an lvalue expression modifies world-owned storage (a mut component/singleton,
// a shared struct's field, or a container inside one), as opposed to a local scratch variable.
static bool is_world_stored_place(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) {
        if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
            && e->object->type.decl && e->object->type.decl->is_shared) {
            return true;
        }
        e = e->object;
    }
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_PARAM && e->param) {
        const type pt = e->param->type;
        if (pt.kind == TY_COMPONENT || pt.kind == TY_SINGLETON) return true;
        if (e->param->mode == PARAM_MUT || e->param->is_out) return true;
    }
    if (e->kind == E_NAME && e->bind == BIND_FIELD) return true;
    return false;
}

// `fn` changes the text, lists or grids objects of the type `owner` keep, which are in a heap of its own (assign_heaps)
static void shared_add_heap(decl *fn, const decl *owner)
{
    fn->writes_text = true;
    for (int i = 0; i < fn->heap_owners.count; i++) {
        if (fn->heap_owners.items[i] == owner) return;
    }
    vec_push(fn->heap_owners, (decl *)owner);
}

static void shared_add_heaps(decl *fn, const comp_mask of)
{
    for (int i = 0; i < shared_prog->shared_structs.count; i++) {
        const decl *d = shared_prog->shared_structs.items[i];
        if (mask_has(of, i) && decl_holds_text(d)) shared_add_heap(fn, d);
    }
}

typedef VEC(shared_read) shared_reads;

static bool shared_note_field(shared_reads *list, const decl *d, const field *f)
{
    for (int i = 0; i < list->count; i++) {
        const shared_read had = list->items[i];
        if (had.of == d && (had.field == f || !had.field)) return false;
    }
    const shared_read one = {d, f};
    vec_push(*list, one);
    return true;
}

// `fn` reads the field `f` of objects of the type `d`, or all of theirs (NULL)
static void shared_note_reads(decl *fn, const decl *d, const field *f)
{
    if (!d || !d->is_shared || d->shared_index < 0) return;
    fn->shared_reads = mask_or(fn->shared_reads, mask_bit(d->shared_index));
    (void)shared_note_field((shared_reads *)(void *)&fn->shared_fields, d, f);
}

// `fn` reads a value of type `t` through, as its text does: every object in it, with those in them
static void shared_note_whole_of(decl *fn, const type t, type_walk *been)
{
    if (!t.decl || !type_walk_new(been, t.decl) || !mask_any(shared_type_mask(t))) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        for (int i = 0; i < fn->shared_fields.count; i++) {
            if (fn->shared_fields.items[i].of == t.decl && !fn->shared_fields.items[i].field) return; // Been through
        }
        shared_note_reads(fn, t.decl, NULL);
    }
    for (int i = 0; i < t.decl->fields.count; i++) shared_note_whole_of(fn, t.decl->fields.items[i].type, been);
}

static void shared_note_whole(decl *fn, const type t)
{
    type_walk been = {0};
    shared_note_whole_of(fn, t, &been);
}

// The stores of `m`, and of every object theirs can come to
static comp_mask shared_mask_from(comp_mask m)
{
    for (bool changed = true; changed;) {
        const comp_mask had = m;
        for (int i = 0; i < shared_prog->shared_structs.count; i++) {
            if (mask_has(m, i)) m = mask_or(m, shared_decl_fields_mask(shared_prog->shared_structs.items[i]));
        }
        changed = !mask_eq(had, m);
    }
    return m;
}

// The stores of the objects that may go once `code` is done: those it made, or may have let go of, and those they have
static comp_mask shared_goes(const decl *code) { return shared_mask_from(mask_or(code->shared_rcs, code->shared_allocs)); }
comp_mask shared_goes_of(const decl *code) { return shared_goes(code); }

// Whether the code of `to` is gone through here, and says itself which places it puts another object in (shared_take_calls):
// what it's handed may be the caller's own component, which a method of a class is for each field it sets
static bool shared_says_itself(const decl *to)
{
    return to && to->body && !to->is_extern && !to->is_worker && !to->is_virtual && !to->is_override && !to->replaced_by;
}

// `fn` hands a place to code that changes it, `to`'s or NULL for the language's own: where that is an object's text or list,
// the match's heap is written
static void shared_hands_out(decl *fn, const expr *place, const decl *to)
{
    if (place->kind == E_THIS || !is_world_stored_place(place)) return;
    const decl *const owner = shared_member_owner(fn, place);
    if (owner && type_in_heap(place->type)) shared_add_heap(fn, owner);
    if (!shared_says_itself(to)) fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask(place->type));
}

// `fn` runs code that isn't followed: it may do anything to any object
static void shared_note_unknown(decl *fn)
{
    fn->shared_reads = fn->shared_writes = fn->shared_allocs = fn->shared_rcs = shared_every;
    fn->shared_unknown = true;
    shared_add_heaps(fn, shared_every);
}

static void shared_note_writes(decl *fn, const decl *owner, const field *f, const bool reads)
{
    if (owner->shared_index < 0) return;
    fn->shared_writes = mask_or(fn->shared_writes, mask_bit(owner->shared_index));
    (void)shared_note_field((shared_reads *)(void *)&fn->shared_changes, owner, f);
    if (reads) shared_note_reads(fn, owner, f);
}

static void shared_walk_stmt(decl *fn, const stmt *s);
static void shared_walk_expr(decl *fn, const expr *e, bool write_target, bool compound);
static void shared_note_call(decl *fn, decl *to, bool with_block);

static void shared_note_object(decl *fn, const decl *d)
{
    if (d->shared_index >= 0) fn->shared_allocs = mask_or(fn->shared_allocs, mask_bit(d->shared_index));
    fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(d));
    if (decl_holds_text(d)) shared_add_heap(fn, d);
}

// `fn` makes a value of type `t` with nothing said of it, so with what its fields start as
static void shared_note_default_of(decl *fn, const type t, type_walk *been)
{
    if (!t.decl || !type_walk_new(been, t.decl)) return;
    if (t.kind == TY_ARRAY) shared_note_default_of(fn, t.decl->fields.items[0].type, been);
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_EVENT && t.kind != TY_SINGLETON) return;
    if (t.decl->optional_of || (t.decl->is_shared && !t.decl->is_object)) return;
    if (t.decl->is_shared) shared_note_object(fn, t.decl);
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (f->default_value) shared_walk_expr(fn, f->default_value, false, false);
        else shared_note_default_of(fn, f->type, been);
    }
}

static void shared_note_default(decl *fn, const type t)
{
    type_walk been = {0};
    shared_note_default_of(fn, t, &been);
}

// ...and the values an entity's new component, an event or a World's Set puts in the match, which hold what's in them
static void shared_note_put(decl *fn, const decl *d)
{
    if (d) fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(d));
}

// The functions that take a block whose code is being gone through as their caller's: it's written where they're called
static VEC(const decl *) shared_copied;

// `e` spawns a prefab: its row makes what each entity of the tree has, below the root too, of what the prefab says of it and what
// it starts with. Of a value, any of those it can name
static void shared_note_prefab(decl *fn, const expr *e)
{
    for (int i = 0; i < e->prefab_choices.count; i++) shared_note_prefab(fn, e->prefab_choices.items[i]);
    for (int i = 0; e->prefab && i < e->prefab->entities.count; i++) {
        const expr *const spawn = e->prefab->entities.items[i].spawn;
        for (int j = 0; j < spawn->args.count; j++) {
            const expr *const given = spawn->args.items[j];
            if (!given->type_decl) continue;
            shared_note_put(fn, given->type_decl);
            shared_note_default(fn, (type){TY_COMPONENT, given->type_decl});
            shared_walk_expr(fn, given, false, false);
        }
    }
}

// `fn` calls `to` with a block: `to`'s code is `fn`'s, and so is the block's, which shared_walk_expr goes through where it is
static void shared_note_copied(decl *fn, const decl *to)
{
    for (int i = 0; i < shared_copied.count; i++) {
        if (shared_copied.items[i] != to) continue;
        shared_note_unknown(fn);
        return;
    }
    decl one = {.kind = to->kind, .owner = to->owner, .is_view = fn->is_view, .is_local = fn->is_local};
    vec_push(shared_copied, to);
    shared_walk_stmt(&one, to->body);
    shared_copied.count--;
    fn->shared_reads = mask_or(fn->shared_reads, one.shared_reads);
    fn->shared_writes = mask_or(fn->shared_writes, one.shared_writes);
    fn->shared_allocs = mask_or(fn->shared_allocs, one.shared_allocs);
    fn->shared_rcs = mask_or(fn->shared_rcs, one.shared_rcs);
    fn->shared_locals = mask_or(fn->shared_locals, one.shared_locals);
    fn->shared_unknown |= one.shared_unknown;
    for (int i = 0; i < one.shared_fields.count; i++) shared_note_reads(fn, one.shared_fields.items[i].of, one.shared_fields.items[i].field);
    for (int i = 0; i < one.shared_changes.count; i++) {
        (void)shared_note_field((shared_reads *)(void *)&fn->shared_changes, one.shared_changes.items[i].of, one.shared_changes.items[i].field);
    }
    for (int i = 0; i < one.shared_calls.count; i++) shared_note_call(fn, one.shared_calls.items[i], false);
    for (int i = 0; i < one.heap_owners.count; i++) shared_add_heap(fn, one.heap_owners.items[i]);
}

// `fn` calls `to`: what that does to objects is done by `fn` (analyze_shared_structs), and it's anything where the code
// that runs may be other code than `to`'s own
static void shared_note_call(decl *fn, decl *to, const bool with_block)
{
    if (to->is_virtual || to->is_override || to->replaced_by || (to->takes_action && !with_block)) shared_note_unknown(fn);
    else if (to->takes_action) {
        shared_note_copied(fn, to);
        return;
    }
    for (int i = 0; i < fn->shared_calls.count; i++) if (fn->shared_calls.items[i] == to) return;
    vec_push(fn->shared_calls, to);
}

// A list's, map's, set's, grid's or generator's own methods that leave it as it is: any other is taken to change it
static bool shared_leaves(const expr *e)
{
    static const char *const leaves[] = {"Contains", "Copy", "Get", "Has", "IndexOf", "Split", "ToBytes", "TryGet"};
    for (size_t i = 0; i < sizeof leaves / sizeof leaves[0]; i++) if (str_eq_c(e->name, leaves[i])) return true;
    return false;
}

static void shared_walk_expr(decl *fn, const expr *e, const bool write_target, const bool compound)
{
    if (!e) return;
    if (e->kind == E_NAME || e->kind == E_MEMBER) {
        const decl *owner = e->kind == E_NAME ? (e->bind == BIND_FIELD && fn->owner && fn->owner->is_shared ? fn->owner : NULL)
                          : e->object->type.kind == TY_STRUCT && e->object->type.decl->is_shared ? e->object->type.decl : NULL;
        if (owner && write_target) shared_note_writes(fn, owner, e->field, compound);
        else if (owner) shared_note_reads(fn, owner, e->field);
        if (e->property && e->property->get) shared_note_call(fn, e->property->get, false);
        // (Which object it is of is read, never written)
        if (e->kind == E_MEMBER) shared_walk_expr(fn, e->object, write_target && !owner, compound && !owner);
        return;
    }
    if (e->kind == E_INDEX) {
        shared_walk_expr(fn, e->object, write_target, compound);
        shared_walk_expr(fn, e->lhs, false, false);
        // An element's place, or a map's new entry, is in the heap of whose list or map it is, whatever it holds
        const decl *const owner = write_target && e->object->type.kind != TY_ARRAY ? shared_member_owner(fn, e->object) : NULL;
        if (owner) shared_add_heap(fn, owner);
        if (write_target && e->object->type.kind == TY_MAP) shared_note_default(fn, e->type); // A new entry's, for a key it hasn't
        return;
    }
    if (e->lambda) shared_note_unknown(fn);
    if (e->type.kind == TY_STRING) { // The text of what's in it, however it is asked for
        for (int i = 0; !e->method && i < e->args.count; i++) shared_note_whole(fn, e->args.items[i]->type);
        if (e->object && !e->method) shared_note_whole(fn, e->object->type);
        if (e->kind == E_BINARY && e->lhs) shared_note_whole(fn, e->lhs->type);
        if (e->kind == E_BINARY && e->rhs) shared_note_whole(fn, e->rhs->type);
    }
    if (e->method) shared_note_call(fn, e->method, e->block && e->method->body);
    if (e->kind == E_LITERAL) {
        const decl *d = e->type_decl ? e->type_decl : e->type.decl;
        if (!d) return; // In a branch a generic's type arguments leave out
        if (d->is_shared) shared_note_object(fn, d);
        if (e->of_value && !d->is_shared) shared_note_reads(fn, e->inits.items[0].value->type.decl, NULL); // The plain value of an object
        for (int i = 0; !e->of_value && i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            bool said = false;
            for (int k = 0; k < e->inits.count && !said; k++) said = e->inits.items[k].field == f;
            if (said) continue;
            if (f->default_value) shared_walk_expr(fn, f->default_value, false, false);
            else shared_note_default(fn, f->type);
        }
    } else if (e->kind == E_DEFAULT || (e->kind == E_DEFAULTED && !fn->is_view && !fn->is_local)) { // (hoist_unwrap)
        shared_note_default(fn, e->type);
    } else if (e->kind == E_LIST && e->sized) {
        shared_note_default(fn, e->type.decl->fields.items[0].type);
    } else if (e->kind == E_STEP) {
        shared_walk_expr(fn, e->lhs, true, true);
        shared_walk_stmt(fn, e->step);
        return;
    }
    if (e->kind == E_CALL || e->kind == E_METHOD) {
        const bool routine = e->call == CALL_FUNCTION || e->call == CALL_METHOD;
        if ((routine && !e->method) || (e->call == CALL_ACTION && !shared_copied.count)) shared_note_unknown(fn); // A function value, or its caller's block
        if (e->call == CALL_SPAWN || e->call == CALL_LOAD) {
            for (int i = 0; i < shared_prog->components.count; i++) {
                if (!mask_has(e->spawn_mask, i)) continue;
                shared_note_put(fn, shared_prog->components.items[i]);
                shared_note_default(fn, (type){TY_COMPONENT, shared_prog->components.items[i]});
            }
            shared_note_prefab(fn, e);
            if (e->call == CALL_LOAD) shared_note_unknown(fn);
        }
        if (e->call == CALL_SPAWN || e->call == CALL_ADD) {
            for (int i = 0; i < e->args.count; i++) {
                const expr *arg = e->args.items[i];
                fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask(arg->type));
                shared_note_put(fn, arg->type_decl);
                if (arg->type_decl && arg->kind != E_LITERAL) shared_note_default(fn, (type){TY_COMPONENT, arg->type_decl});
            }
        }
        if (e->call == CALL_SEND || (e->call == CALL_WORLD && (str_eq_c(e->name, "Set") || str_eq_c(e->name, "Edit")))) shared_note_put(fn, e->type_decl);
        if (e->call == CALL_SNAP && e->type_decl) { // It marks the objects that jump with it
            fn->shared_writes = mask_or(fn->shared_writes, shared_mask_from(shared_type_mask(e->object->type)));
        }
        const type_kind held = e->kind == E_METHOD && e->object && !e->method ? e->object->type.kind : TY_ERROR;
        const bool changes = e->method ? e->method->is_mut_method
                           : e->call == CALL_RANDOM || e->call == CALL_SKINNED || e->call == CALL_VISIBILITY
                             || ((held == TY_LIST || held == TY_MAP || held == TY_SET || held == TY_GRID || held == TY_ARRAY) && !shared_leaves(e));
        if (e->kind == E_METHOD && e->object) {
            if (changes) shared_hands_out(fn, e->object, e->method);
            shared_walk_expr(fn, e->object, changes, changes);
            if (held == TY_LIST && str_eq_c(e->name, "Resize")) shared_note_default(fn, e->object->type.decl->fields.items[0].type);
        }
        for (int i = 0; i < e->args.count; i++) {
            const param *p = e->method && i < e->method->params.count ? &e->method->params.items[i] : NULL;
            const bool changed = e->args.items[i]->is_out || (p ? p->mode == PARAM_MUT : ((e->arg_mut | e->arg_out) >> (i < 31 ? i : 31) & 1u) != 0);
            if (changed) shared_hands_out(fn, e->args.items[i], e->method);
            shared_walk_expr(fn, e->args.items[i], changed, changed);
        }
    } else {
        shared_walk_expr(fn, e->object, false, false);
        for (int i = 0; i < e->args.count; i++) shared_walk_expr(fn, e->args.items[i], false, false);
    }
    shared_walk_expr(fn, e->lhs, false, false);
    shared_walk_expr(fn, e->rhs, false, false);
    shared_walk_expr(fn, e->cond, false, false);
    shared_walk_expr(fn, e->priority_arg, false, false);
    for (int i = 0; i < e->inits.count; i++) shared_walk_expr(fn, e->inits.items[i].value, false, false);
    shared_walk_stmt(fn, e->block);
    shared_walk_stmt(fn, e->step);
    for (int i = 0; i < 2; i++) shared_walk_stmt(fn, e->compare[i]);
}

// The parallel loop whose steps are gone through on their own (rows_change_objects): what one writes of the loop's own
// list or grid goes into its task's copy, which the loop's thread puts back, so a step changes no object by it
static const stmt *shared_steps;

static void shared_walk_stmt(decl *fn, const stmt *s)
{
    if (!s) return;
    if ((s->kind == S_VAR || s->kind == S_FOREACH || s->kind == S_PARALLEL) && s->type.kind != TY_VOID) {
        fn->shared_locals = mask_or(fn->shared_locals, shared_type_mask(s->type));
    }
    for (int i = 0; s->query && i < s->query->query.count; i++) { // A row's local fields are made when it's first reached, with what they start as
        const type of = s->query->query.items[i].type;
        if ((of.kind == TY_COMPONENT || of.kind == TY_SINGLETON) && of.decl->local_part) shared_note_default(fn, (type){TY_COMPONENT, of.decl->local_part});
    }
    if (s->operator_decl) shared_note_call(fn, s->operator_decl, false);
    if (s->kind == S_ASSIGN && shared_steps && shared_steps->windowed && s->target->window && !mask_any(shared_type_mask(s->target->type))) {
        shared_walk_expr(fn, s->target, false, false);
    } else if (s->kind == S_ASSIGN) {
        shared_walk_expr(fn, s->target, true, s->op != T_ASSIGN || s->property_set);
        const decl *owner = shared_member_owner(fn, s->target);
        if (owner && type_in_heap(s->target->type)) shared_add_heap(fn, owner);
        if (is_world_stored_place(s->target)) shared_hands_out(fn, s->target, NULL);
    } else {
        shared_walk_expr(fn, s->target, false, false);
    }
    shared_walk_expr(fn, s->value, false, false);
    shared_walk_expr(fn, s->cond, false, false);
    shared_walk_expr(fn, s->property_set, false, false);
    shared_walk_expr(fn, s->by, false, false);
    shared_walk_expr(fn, s->offset, false, false);
    shared_walk_stmt(fn, s->init);
    shared_walk_stmt(fn, s->step);
    shared_walk_stmt(fn, s->then_stmt);
    shared_walk_stmt(fn, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) shared_walk_stmt(fn, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *part = &s->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) shared_walk_expr(fn, part->labels.items[k], false, false);
        for (int k = 0; k < part->body.count; k++) shared_walk_stmt(fn, part->body.items[k]);
    }
}

// Takes in what the functions `fn` calls do to objects. Whether that's more than was known
static bool shared_take_calls(decl *fn)
{
    bool changed = false;
    for (int i = 0; i < fn->shared_calls.count; i++) {
        const decl *to = fn->shared_calls.items[i];
        if (to->is_worker) continue; // Its objects are no one else's
        const comp_mask *from[] = {&to->shared_reads, &to->shared_writes, &to->shared_allocs, &to->shared_rcs};
        comp_mask *into[] = {&fn->shared_reads, &fn->shared_writes, &fn->shared_allocs, &fn->shared_rcs};
        for (int k = 0; k < 4; k++) {
            const comp_mask all = mask_or(*into[k], *from[k]);
            if (mask_eq(all, *into[k])) continue;
            *into[k] = all;
            changed = true;
        }
        for (int k = 0; k < to->heap_owners.count; k++) {
            const decl *const owner = to->heap_owners.items[k];
            const int had = fn->heap_owners.count;
            if (!owner || owner->is_shared) shared_add_heap(fn, owner);
            changed |= fn->heap_owners.count != had;
        }
    }
    return changed;
}

static bool shared_expr_equal(const expr *a, const expr *b)
{
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind) return false;
    switch (a->kind) {
    case E_NAME:
        return a->bind == b->bind
            && (a->bind == BIND_LOCAL ? a->local == b->local
                : a->bind == BIND_PARAM ? a->param == b->param
                : a->bind == BIND_CONST ? a->constant == b->constant
                : str_eq(a->name, b->name));
    case E_MEMBER:
        return a->field == b->field && a->property == b->property && a->local_field == b->local_field
            && a->swizzle_len == b->swizzle_len && str_eq(a->member, b->member)
            && shared_expr_equal(a->object, b->object);
    case E_INDEX:
        return shared_expr_equal(a->object, b->object) && shared_expr_equal(a->lhs, b->lhs);
    case E_INT: return a->int_value == b->int_value;
    case E_FLOAT: return a->float_value == b->float_value;
    case E_BOOL: return a->bool_value == b->bool_value;
    case E_BINARY: return a->op == b->op && shared_expr_equal(a->lhs, b->lhs) && shared_expr_equal(a->rhs, b->rhs);
    case E_UNARY: return a->op == b->op && shared_expr_equal(a->lhs, b->lhs);
    default: return false;
    }
}

// Helper predicate: a user function/method with known read-only effects (safe to call in parallel gather).
static bool shared_fn_is_readonly_helper(const decl *cal)
{
    if (!cal || !cal->body || cal->is_extern || cal->reaches_extern || cal->is_async || cal->starts_tasks
        || cal->spawns || cal->logs || cal->writes_text || cal->is_mut_method || cal->rolls
        || cal->world_uses.count || cal->borrows_queries || cal->takes_action
        || cal->is_virtual || cal->is_override || cal->replaced_by
        || cal->fails.kind != TY_VOID) return false;
    if (mask_any(cal->shared_writes) || mask_any(cal->shared_allocs) || mask_any(cal->shared_rcs)) return false;
    for (int i = 0; i < cal->params.count; i++) {
        const param *p = &cal->params.items[i];
        if (p->mode != PARAM_READ || p->is_out || p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) return false;
    }
    return true;
}

static bool shared_fn_only_handle_stmt(const decl *cal, const decl *store_decl, const param *hparam,
                                       const stmt *s, const int depth);

static bool shared_fn_is_own_handle(const decl *cal, const param *hparam, const expr *e)
{
    if (!e) return false;
    if (hparam) return e->kind == E_NAME && e->bind == BIND_PARAM && e->param == hparam;
    return e->kind == E_THIS && cal->owner != NULL;
}

static bool shared_fn_only_handle_expr(const decl *cal, const decl *store_decl, const param *hparam,
                                       const expr *e, const int depth)
{
    if (!e) return true;
    if (depth > 8) return false;
    if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
        && e->object->type.decl == store_decl) {
        return shared_fn_is_own_handle(cal, hparam, e->object);
    }
    if (e->block || e->lambda) return false;
    if (e->method) {
        const decl *sub = e->method;
        if (!sub->body || sub->is_extern || sub->reaches_extern || sub->is_async || sub->starts_tasks
            || sub->spawns || sub->logs || sub->writes_text || sub->rolls || sub->world_uses.count
            || sub->is_virtual || sub->is_override || sub->replaced_by) return false;
        if (mask_any(sub->shared_allocs) || mask_any(sub->shared_rcs)) return false;
        if (mask_has(sub->shared_reads, store_decl->shared_index)
            || mask_has(sub->shared_writes, store_decl->shared_index)) {
            const param *sub_hp = NULL;
            if (sub->owner == store_decl) {
                if (!shared_fn_is_own_handle(cal, hparam, e->object)) return false;
            } else {
                int matches = 0;
                for (int i = 0; i < sub->params.count; i++) {
                    if (sub->params.items[i].type.kind == TY_STRUCT && sub->params.items[i].type.decl == store_decl) {
                        if (i >= e->args.count || !shared_fn_is_own_handle(cal, hparam, e->args.items[i])) return false;
                        sub_hp = &sub->params.items[i];
                        matches++;
                    }
                }
                if (matches != 1) return false;
            }
            if (!shared_fn_only_handle_stmt(sub, store_decl, sub_hp, sub->body, depth + 1)) return false;
        }
    }
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->object, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->lhs, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->rhs, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->cond, depth)) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->args.items[i], depth)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->inits.items[i].value, depth)) return false;
    }
    return true;
}

static bool shared_fn_only_handle_stmt(const decl *cal, const decl *store_decl, const param *hparam,
                                       const stmt *s, const int depth)
{
    if (!s) return true;
    if (s->cases.count || s->property_set || s->operator_decl) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->cond, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->value, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->target, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->init, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->step, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->then_stmt, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->else_stmt, depth)) return false;
    for (int i = 0; i < s->stmts.count; i++) {
        if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->stmts.items[i], depth)) return false;
    }
    return true;
}

// Helper predicate: a user function/method that only mutates plain fields of a single `shared struct` handle.
static bool shared_fn_is_single_handle_mutator(const decl *cal, const decl *store_decl, int *out_param_idx)
{
    if (!cal || !store_decl || !store_decl->is_shared || store_decl->shared_index < 0) return false;
    if (!cal->body || cal->is_extern || cal->reaches_extern || cal->is_async || cal->starts_tasks
        || cal->spawns || cal->logs || cal->writes_text || cal->rolls || cal->world_uses.count
        || cal->borrows_queries || cal->takes_action || cal->is_mut_method
        || cal->is_virtual || cal->is_override || cal->replaced_by
        || cal->fails.kind != TY_VOID) return false;
    if (mask_any(cal->shared_allocs) || mask_any(cal->shared_rcs)) return false;
    const comp_mask bit = mask_bit(store_decl->shared_index);
    if (!mask_eq(cal->shared_writes, bit)) return false;
    for (int i = 0; i < cal->params.count; i++) {
        const param *p = &cal->params.items[i];
        if (p->mode != PARAM_READ || p->is_out || p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) return false;
    }
    const param *hparam = NULL;
    int pidx = -1;
    if (cal->owner == store_decl) {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl == store_decl) return false;
        }
    } else if (!cal->owner) {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl == store_decl) {
                if (hparam) return false;
                hparam = &cal->params.items[i];
                pidx = i;
            }
        }
        if (!hparam) return false;
    } else {
        return false;
    }
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, cal->body, 0)) return false;
    *out_param_idx = pidx;
    return true;
}

static bool shared_expr_reads_written(const expr *e, const comp_mask written)
{
    if (!e) return false;
    if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
        && e->object->type.decl && e->object->type.decl->is_shared) {
        const int idx = e->object->type.decl->shared_index;
        if (idx >= 0 && mask_has(written, idx)) return true;
    }
    if (e->block || e->lambda) return true;
    if (e->method) {
        if (mask_any(mask_and(e->method->shared_reads, written))
            || mask_any(mask_and(e->method->shared_writes, written))) return true;
    }
    if (shared_expr_reads_written(e->object, written)) return true;
    if (shared_expr_reads_written(e->lhs, written)) return true;
    if (shared_expr_reads_written(e->rhs, written)) return true;
    if (shared_expr_reads_written(e->cond, written)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (shared_expr_reads_written(e->args.items[i], written)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (shared_expr_reads_written(e->inits.items[i].value, written)) return true;
    }
    return false;
}

static bool shared_expr_is_pure(const expr *e)
{
    if (!e) return true;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_NULL:
    case E_NAME:
        return true;
    case E_MEMBER:
        return !e->property && shared_expr_is_pure(e->object);
    case E_INDEX:
        return shared_expr_is_pure(e->object) && shared_expr_is_pure(e->lhs);
    case E_BINARY:
        return (!e->method || shared_fn_is_readonly_helper(e->method)) && shared_expr_is_pure(e->lhs) && shared_expr_is_pure(e->rhs);
    case E_UNARY:
        return (!e->method || shared_fn_is_readonly_helper(e->method)) && shared_expr_is_pure(e->lhs);
    case E_CONDITIONAL:
        return shared_expr_is_pure(e->cond) && shared_expr_is_pure(e->lhs) && shared_expr_is_pure(e->rhs);
    case E_CALL:
    case E_METHOD:
        if (e->block) return false;
        if (e->method) {
            if (!shared_fn_is_readonly_helper(e->method)) return false;
            if (e->object && !shared_expr_is_pure(e->object)) return false;
            for (int i = 0; i < e->args.count; i++) {
                if (!shared_expr_is_pure(e->args.items[i])) return false;
            }
            return true;
        }
        if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_expr_is_pure(e->args.items[i])) return false;
        }
        return true;
    default:
        return false;
    }
}

static bool shared_expr_is_replay_const(const expr *e)
{
    if (!e) return true;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_NULL:
        return true;
    case E_NAME:
        if (e->bind == BIND_CONST || e->bind == BIND_TYPE) return true;
        if (e->bind == BIND_PARAM && e->param && e->param->type.kind == TY_SINGLETON
            && e->param->mode == PARAM_READ && e->param->type.decl && !e->param->type.decl->is_local) return true;
        return false;
    case E_MEMBER:
        return !e->property && shared_expr_is_replay_const(e->object);
    case E_UNARY:
        return !e->method && shared_expr_is_replay_const(e->lhs);
    case E_BINARY:
        return !e->method && shared_expr_is_replay_const(e->lhs) && shared_expr_is_replay_const(e->rhs);
    default:
        return false;
    }
}

static bool shared_type_plain_value(const type t)
{
    if (t.kind == TY_VOID || t.kind == TY_STRING || t.kind == TY_LIST || t.kind == TY_MAP
        || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY || t.kind == TY_OPTIONAL) return false;
    if (t.kind == TY_STRUCT && t.decl) {
        if (t.decl->is_shared) return true;
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (!shared_type_plain_value(t.decl->fields.items[i].type)) return false;
        }
    }
    const layout l = type_layout(t);
    return l.size > 0 && l.size <= 64;
}

// Whether the call `e` reads no object of `store` but the one `handle` names, given to it once.
static bool shared_call_reads_only(const expr *e, const decl *store, const expr *handle)
{
    const decl *cal = e->method;
    const param *own = NULL;
    if (cal->owner == store) {
        if (!e->object || !shared_expr_equal(e->object, handle)) return false;
    } else {
        for (int i = 0; i < cal->params.count; i++) {
            const type t = cal->params.items[i].type;
            if (t.kind != TY_STRUCT || t.decl != store) continue;
            if (own || i >= e->args.count || !shared_expr_equal(e->args.items[i], handle)) return false;
            own = &cal->params.items[i];
        }
        if (!own) return false;
    }
    return shared_fn_only_handle_stmt(cal, store, own, cal->body, 0);
}

static bool shared_gather_collect_rhs(const expr *e, const expr *handle, const comp_mask written,
                                      shared_gather_group *grp)
{
    if (!e) return true;
    if (shared_expr_equal(e, handle)) return true;
    if (!shared_expr_reads_written(e, written)) {
        if (!shared_expr_is_pure(e)) return false;
        if (shared_expr_is_replay_const(e)) return true;
        if (!shared_type_plain_value(e->type)) return false;
        for (int i = 0; i < grp->caps.count; i++) {
            if (shared_expr_equal(grp->caps.items[i].value, e)) return true;
        }
        if (grp->caps.count >= 16) return false;
        const shared_gather_capture cap = {e, grp->caps.count};
        vec_push(grp->caps, cap);
        return true;
    }
    switch (e->kind) {
    case E_MEMBER:
        if (e->object && e->object->type.kind == TY_STRUCT && e->object->type.decl
            && e->object->type.decl->is_shared && e->object->type.decl->shared_index >= 0
            && mask_has(written, e->object->type.decl->shared_index)) {
            return e->field && !e->property && shared_expr_equal(e->object, handle);
        }
        return !e->property && shared_gather_collect_rhs(e->object, handle, written, grp);
    case E_BINARY:
        if (e->method) return false;
        return shared_gather_collect_rhs(e->lhs, handle, written, grp)
            && shared_gather_collect_rhs(e->rhs, handle, written, grp);
    case E_UNARY:
        return !e->method && shared_gather_collect_rhs(e->lhs, handle, written, grp);
    case E_CONDITIONAL:
        return shared_gather_collect_rhs(e->cond, handle, written, grp)
            && shared_gather_collect_rhs(e->lhs, handle, written, grp)
            && shared_gather_collect_rhs(e->rhs, handle, written, grp);
    case E_CALL:
    case E_METHOD:
        if (e->block) return false;
        if (e->method) {
            if (!shared_fn_is_readonly_helper(e->method)) return false;
            // Another object the system writes is changed by its own replay, on another thread at the same time: what the
            // helper reads of the written stores must be the target's own fields.
            const comp_mask other_written = mask_andnot(written, mask_bit(grp->store_decl->shared_index));
            if (mask_any(mask_and(e->method->shared_reads, other_written))) return false;
            if (mask_has(e->method->shared_reads, grp->store_decl->shared_index)
                && !shared_call_reads_only(e, grp->store_decl, handle)) return false;
            if (e->object && !shared_gather_collect_rhs(e->object, handle, written, grp)) return false;
            for (int i = 0; i < e->args.count; i++) {
                if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
            }
            return true;
        }
        if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
        }
        return true;
    default:
        return false;
    }
}

static bool shared_is_gatherable_assign(const stmt *s, const comp_mask written, const decl **out_store,
                                        const expr **out_handle)
{
    if (!s || s->kind != S_ASSIGN || !s->target || s->target->kind != E_MEMBER) return false;
    if (s->target->property || s->target->local_field || !s->target->field || s->target->swizzle_len > 0
        || s->property_set || s->operator_decl) return false;
    const expr *h = s->target->object;
    if (!h || h->type.kind != TY_STRUCT || !h->type.decl || !h->type.decl->is_shared) return false;
    const int idx = h->type.decl->shared_index;
    if (idx < 0 || !mask_has(written, idx)) return false;
    if (!shared_type_plain_value(s->target->field->type)) return false;
    if (s->target->field->type.kind == TY_STRUCT && s->target->field->type.decl
        && s->target->field->type.decl->is_shared) return false;
    if (!shared_expr_is_pure(h) || shared_expr_reads_written(h, written)) return false;
    *out_store = h->type.decl;
    *out_handle = h;
    return true;
}

static bool shared_is_gatherable_call(const stmt *s, const comp_mask written, const decl **out_store,
                                      const expr **out_handle)
{
    if (!s || s->kind != S_EXPR || !s->value) return false;
    const expr *e = s->value;
    if ((e->kind != E_CALL && e->kind != E_METHOD) || !e->method || e->block) return false;
    const decl *cal = e->method;
    const decl *store = NULL;
    const expr *h = NULL;
    if (cal->owner && cal->owner->is_shared) {
        store = cal->owner;
        h = e->object;
    } else {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl
                && cal->params.items[i].type.decl->is_shared) {
                if (store || i >= e->args.count) return false;
                store = cal->params.items[i].type.decl;
                h = e->args.items[i];
            }
        }
    }
    if (!store || !h || store->shared_index < 0 || !mask_has(written, store->shared_index)) return false;
    int pidx = -1;
    if (!shared_fn_is_single_handle_mutator(cal, store, &pidx)) return false;
    const comp_mask other_written = mask_andnot(written, mask_bit(store->shared_index));
    if (mask_any(mask_and(cal->shared_reads, other_written))) return false;
    if (!shared_expr_is_pure(h) || shared_expr_reads_written(h, written)) return false;
    *out_store = store;
    *out_handle = h;
    return true;
}

static bool shared_gather_collect_stmt(const stmt *st, const expr *handle, const comp_mask written,
                                       shared_gather_group *grp)
{
    if (st->kind == S_ASSIGN) return shared_gather_collect_rhs(st->value, handle, written, grp);
    if (st->kind == S_EXPR && st->value) {
        const expr *e = st->value;
        if (e->object && !shared_gather_collect_rhs(e->object, handle, written, grp)) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
        }
        return true;
    }
    return false;
}

static bool shared_gather_walk_stmt(const stmt *s, const comp_mask written, shared_gather_plan *plan);

static bool shared_gather_walk_block(const stmt *block, const comp_mask written, shared_gather_plan *plan)
{
    for (int i = 0; i < block->stmts.count; i++) {
        const stmt *st = block->stmts.items[i];
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_assign(st, written, &store, &handle)
            || shared_is_gatherable_call(st, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_stmt(st, handle, written, &grp)) return false;
            vec_push(grp.stmts, st);
            // Coalesce consecutive writes/calls to the exact same handle expression into one gather entry.
            while (i + 1 < block->stmts.count) {
                const stmt *nxt = block->stmts.items[i + 1];
                const decl *nstore = NULL;
                const expr *nhandle = NULL;
                if (!shared_is_gatherable_assign(nxt, written, &nstore, &nhandle)
                    && !shared_is_gatherable_call(nxt, written, &nstore, &nhandle)) break;
                if (nstore != store || !shared_expr_equal(nhandle, handle)) break;
                if (!shared_gather_collect_stmt(nxt, handle, written, &grp)) return false;
                vec_push(grp.stmts, nxt);
                i++;
            }
            vec_push(plan->groups, grp);
            continue;
        }
        if (!shared_gather_walk_stmt(st, written, plan)) return false;
    }
    return true;
}

static bool shared_gather_walk_stmt(const stmt *s, const comp_mask written, shared_gather_plan *plan)
{
    if (!s) return true;
    switch (s->kind) {
    case S_BLOCK:
        return shared_gather_walk_block(s, written, plan);
    case S_VAR:
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    case S_ASSIGN: {
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_assign(s, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_rhs(s->value, handle, written, &grp)) return false;
            vec_push(grp.stmts, s);
            vec_push(plan->groups, grp);
            return true;
        }
        return !s->property_set && !s->operator_decl && shared_expr_is_pure(s->target) && shared_expr_is_pure(s->value)
            && !shared_expr_reads_written(s->target, written) && !shared_expr_reads_written(s->value, written);
    }
    case S_EXPR: {
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_call(s, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_stmt(s, handle, written, &grp)) return false;
            vec_push(grp.stmts, s);
            vec_push(plan->groups, grp);
            return true;
        }
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    }
    case S_RETURN:
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    case S_IF:
        return shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && shared_gather_walk_stmt(s->then_stmt, written, plan)
            && shared_gather_walk_stmt(s->else_stmt, written, plan);
    case S_WHILE:
        return shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && shared_gather_walk_stmt(s->then_stmt, written, plan);
    case S_FOR:
        return (!s->init || (s->init->kind == S_VAR && shared_expr_is_pure(s->init->value)
                             && !shared_expr_reads_written(s->init->value, written)))
            && shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && (!s->step || (s->step->kind == S_ASSIGN && shared_expr_is_pure(s->step->target)
                             && shared_expr_is_pure(s->step->value)
                             && !shared_expr_reads_written(s->step->target, written)
                             && !shared_expr_reads_written(s->step->value, written)))
            && shared_gather_walk_stmt(s->then_stmt, written, plan);
    default:
        return false;
    }
}

static void plan_shared_gather(const program *prog, decl *sys)
{
    if (sys->kind != DECL_SYSTEM || !sys->per_entity || !sys->body || sys->is_view || sys->is_handler
        || sys->extern_system || sys->reaches_extern || sys->starts_tasks || sys->is_async || sys->is_virtual
        || sys->is_override || sys->replaced_by || sys->is_local || sys->spawns || sys->logs
        || sys->preparation_cpu || sys->preparation_owner || prog->shard_state || prog->rows_whole) return;
    if (!mask_any(sys->shared_writes) || mask_any(sys->shared_allocs) || mask_any(sys->shared_rcs)) return;
    if (sys->writes_text) return;
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes) return;
    }
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->mode == PARAM_MUT || p->type.kind == TY_QUERY || p->type.kind == TY_WORLD) return;
    }

    shared_gather_plan *plan = arena_alloc(sizeof *plan);
    memset(plan, 0, sizeof *plan);
    if (!shared_gather_walk_stmt(sys->body, sys->shared_writes, plan) || plan->groups.count == 0) return;
    sys->shared_gather = plan;
    sys->gathers_shared_store = true;
}

// Whether a value of type `t` has a list, a map or a set in it at any depth, short of a shared struct's own fields.
static bool shared_alloc_holds_list_in(const type t, type_walk *been)
{
    if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) return true;
    if (!t.decl || (t.kind == TY_STRUCT && t.decl->is_shared)) return false;
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_SINGLETON && t.kind != TY_EVENT
        && t.kind != TY_ARRAY && t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) return false;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (shared_alloc_holds_list_in(t.decl->fields.items[i].type, been)) return true;
    }
    return false;
}

static bool shared_alloc_holds_list(const type t)
{
    type_walk been = {0};
    return shared_alloc_holds_list_in(t, &been);
}

// Once a row made an object for a list (`allow_list_read` false), its list shows it only after the system: nothing may read
// one until then, neither here nor in a function the list is handed to, alone or in what holds it. Naming the holder to
// reach another of its fields reads none.
static bool changes_any_object(const decl *m);

static bool shared_alloc_expr_clean(const expr *e, const bool allow_list_read)
{
    if (!e) return true;
    if (e->block || e->lambda) return false;
    if (!allow_list_read && shared_alloc_holds_list(e->type)) return false;
    if (!allow_list_read && e->kind == E_MEMBER) {
        const expr *holder = e->object;
        while (holder && holder->kind == E_MEMBER) holder = holder->object;
        return !holder || holder->kind == E_NAME || shared_alloc_expr_clean(holder, false);
    }
    if (e->kind == E_LITERAL && e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared) return false;
    if (e->method && changes_any_object(e->method)) return false;
    if (e->kind == E_CALL || e->kind == E_METHOD) {
        if (e->kind == E_METHOD && e->object && !e->method
            && (e->object->type.kind == TY_LIST || e->object->type.kind == TY_MAP || e->object->type.kind == TY_SET)
            && !shared_leaves(e)) {
            if (mask_any(shared_type_mask(e->object->type)) || !allow_list_read) return false;
        }
        if (e->call == CALL_SPAWN || e->call == CALL_ADD || e->call == CALL_SEND || e->call == CALL_WORLD) return false;
    }
    if (!shared_alloc_expr_clean(e->object, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->lhs, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->rhs, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->cond, allow_list_read)) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!shared_alloc_expr_clean(e->args.items[i], allow_list_read)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (!shared_alloc_expr_clean(e->inits.items[i].value, allow_list_read)) return false;
    }
    return true;
}

static bool shared_alloc_walk_stmt(const stmt *s, bool *saw_alloc_into, const bool in_loop)
{
    if (!s) return true;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) {
            if (!shared_alloc_walk_stmt(s->stmts.items[i], saw_alloc_into, in_loop)) return false;
        }
        return true;
    case S_VAR:
        return shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    case S_EXPR:
    case S_RETURN:
        return shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    case S_ASSIGN: {
        const expr *t = s->target;
        if (!t || s->property_set || (s->operator_decl && changes_any_object(s->operator_decl))) return false;
        // Form 2: list[i] = SharedStruct { ... }
        if (s->op == T_ASSIGN && t->kind == E_INDEX && t->object && t->object->type.kind == TY_LIST
            && t->type.kind == TY_STRUCT && t->type.decl && t->type.decl->is_shared
            && !decl_holds_text(t->type.decl) && !mask_any(shared_decl_fields_mask(t->type.decl))
            && !t->type.decl->can_cycle
            && is_world_stored_place(t->object)
            && s->value && s->value->kind == E_LITERAL && s->value->type_decl == t->type.decl && !s->value->of_value
            && !s->value->hoisted && !s->value->kept) {
            if (in_loop || *saw_alloc_into) return false;
            if (!shared_alloc_expr_clean(t->lhs, true)) return false;
            for (int i = 0; i < s->value->inits.count; i++) {
                if (!shared_alloc_expr_clean(s->value->inits.items[i].value, true)) return false;
            }
            *saw_alloc_into = true;
            return true;
        }
        // Form 1: world_place = handle_expr (direct shared struct field/component slot, non-list-index)
        if (s->op == T_ASSIGN && t->kind != E_INDEX
            && t->type.kind == TY_STRUCT && t->type.decl && t->type.decl->is_shared
            && !decl_holds_text(t->type.decl) && !mask_any(shared_decl_fields_mask(t->type.decl))
            && !t->type.decl->can_cycle
            && is_world_stored_place(t)) {
            return shared_alloc_expr_clean(t, !*saw_alloc_into)
                && shared_alloc_expr_clean(s->value, !*saw_alloc_into);
        }
        // Any other world-stored place holding a shared struct is not deferred-logged.
        if (is_world_stored_place(t) && mask_any(shared_type_mask(t->type))) return false;
        return shared_alloc_expr_clean(t, !*saw_alloc_into)
            && shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    }
    case S_IF: {
        const bool prev = *saw_alloc_into;
        if (!shared_alloc_expr_clean(s->cond, !prev)) return false;
        bool t_saw = prev, e_saw = prev;
        if (!shared_alloc_walk_stmt(s->then_stmt, &t_saw, in_loop)) return false;
        if (s->else_stmt && !shared_alloc_walk_stmt(s->else_stmt, &e_saw, in_loop)) return false;
        *saw_alloc_into = t_saw || e_saw;
        return true;
    }
    case S_WHILE:
        if (*saw_alloc_into) return false;
        return shared_alloc_expr_clean(s->cond, true)
            && shared_alloc_walk_stmt(s->then_stmt, saw_alloc_into, true);
    case S_FOR:
        if (*saw_alloc_into) return false;
        return (!s->init || shared_alloc_walk_stmt(s->init, saw_alloc_into, true))
            && shared_alloc_expr_clean(s->cond, true)
            && (!s->step || shared_alloc_walk_stmt(s->step, saw_alloc_into, true))
            && shared_alloc_walk_stmt(s->then_stmt, saw_alloc_into, true);
    default:
        return false;
    }
}

static void plan_shared_alloc_gather(const program *prog, decl *sys)
{
    if (sys->kind != DECL_SYSTEM || !sys->per_entity || !sys->body || sys->is_view || sys->is_handler
        || sys->extern_system || sys->reaches_extern || sys->starts_tasks || sys->is_async || sys->is_virtual
        || sys->is_override || sys->replaced_by || sys->is_local || sys->spawns || sys->logs
        || sys->preparation_cpu || sys->preparation_owner || prog->shard_state || prog->rows_whole) return;
    if (sys->gathers || sys->gathers_shared_store) return;
    if (!mask_any(sys->shared_allocs) && !mask_any(sys->shared_rcs)) return;
    if (mask_any(sys->shared_writes)) return;
    if (mask_any(mask_and(sys->shared_reads, mask_or(sys->shared_allocs, sys->shared_rcs)))) return;
    if ((sys->task_access[0] | sys->task_access[1]) & 2u) return;
    if (sys->writes_text) {
        if (!sys->heap_owners.count) return;
        for (int i = 0; i < sys->heap_owners.count; i++) {
            const decl *owner = sys->heap_owners.items[i];
            if (!owner || !owner->heap_id) return;
        }
    }
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes) return;
    }
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if ((p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT)
            || p->type.kind == TY_QUERY || p->type.kind == TY_WORLD) return;
    }
    bool saw_alloc_into = false;
    if (!shared_alloc_walk_stmt(sys->body, &saw_alloc_into, false)) return;
    sys->gathers_shared_alloc = true;
    if (sys->writes_text) {
        for (int i = 0; i < sys->heap_owners.count; i++) {
            if (sys->heap_owners.items[i]) sys->heap_owners.items[i]->heap_runs = true;
        }
    }
}

// ---------------------------------------------------------------------------
// Statement-level backward liveness for immediate-free (`stmt.shared_free_now`)
//
// Tracks up to 64 local variables / value parameters (plus `this` for shared
// struct methods) whose types hold any `shared struct`. An `S_ASSIGN` to a
// world-stored `shared struct` T can immediately free the overwritten object
// (when rc reaches 0) iff:
//   - T is non-cyclic and has no owned fields (`!decl_needs_own(T) && !T->can_cycle`),
//   - no tracked local/value-param holding T is live AFTER this statement, and
//   - no caller has a local/value-param holding T live across any call to `fn`.

// Whether an object of `d` has a task's handle, which the tasks are told of as the object goes (shared_drops)
static bool shared_holds_task(const decl *d, const int depth)
{
    for (int i = 0; depth < 16 && i < d->fields.count; i++) {
        const type t = d->fields.items[i].type;
        if ((t.kind == TY_STRUCT || t.kind == TY_ARRAY) && t.decl && !t.decl->is_shared && (t.decl->task_handle || shared_holds_task(t.decl, depth + 1))) return true;
    }
    return false;
}

typedef struct shared_live_var {
    const void *key; // `const stmt *` (BIND_LOCAL), `const param *` (BIND_PARAM), or `fn` (method `this`)
    comp_mask types;
} shared_live_var;

typedef struct shared_live_ctx {
    decl *fn;
    shared_live_var vars[64];
    int count;
    bool overflow;
    bool record_calls;
    bool mark;
    bool changed;
    bool renews;    // Some `x = x.Copy()` asks first whether anything else has the object
    comp_mask held; // What code around the statement holds in no variable: the object whose list a loop goes over
} shared_live_ctx;

// The types of the objects a part of `e` can come to while `e` is worked out: what waits in a temporary holds one
static comp_mask shared_types_met(const expr *e)
{
    if (!e) return mask_none();
    if (e->block || e->lambda || e->step) return shared_every;
    comp_mask m = shared_type_mask(e->type);
    m = mask_or(m, shared_types_met(e->object));
    m = mask_or(m, shared_types_met(e->lhs));
    m = mask_or(m, shared_types_met(e->rhs));
    m = mask_or(m, shared_types_met(e->cond));
    m = mask_or(m, shared_types_met(e->priority_arg));
    for (int i = 0; i < e->args.count; i++) m = mask_or(m, shared_types_met(e->args.items[i]));
    for (int i = 0; i < e->inits.count; i++) m = mask_or(m, shared_types_met(e->inits.items[i].value));
    return m;
}

static void shared_live_add_var(shared_live_ctx *ctx, const void *key, const type t)
{
    if (ctx->overflow || !key) return;
    const comp_mask m = shared_type_mask(t);
    if (!mask_any(m)) return;
    for (int i = 0; i < ctx->count; i++) {
        if (ctx->vars[i].key == key) return;
    }
    if (ctx->count >= 64) {
        ctx->overflow = true;
        return;
    }
    ctx->vars[ctx->count].key = key;
    ctx->vars[ctx->count].types = m;
    ctx->count++;
}

static int shared_live_find(const shared_live_ctx *ctx, const void *key)
{
    if (!key) return -1;
    for (int i = 0; i < ctx->count; i++) {
        if (ctx->vars[i].key == key) return i;
    }
    return -1;
}

static comp_mask shared_live_types(const shared_live_ctx *ctx, const uint64_t live_bits)
{
    comp_mask m = mask_or(ctx->fn->shared_caller_live, ctx->held);
    if (ctx->overflow) return mask_or(m, ctx->fn->shared_locals);
    for (int i = 0; i < ctx->count; i++) {
        if ((live_bits >> i) & UINT64_C(1)) m = mask_or(m, ctx->vars[i].types);
    }
    return m;
}

static void shared_live_collect_stmt(shared_live_ctx *ctx, const stmt *s);

static void shared_live_collect_expr(shared_live_ctx *ctx, const expr *e)
{
    if (!e || ctx->overflow) return;
    if (e->lambda) { ctx->overflow = true; return; }
    if (e->binding) shared_live_add_var(ctx, e->binding, e->binding->type);
    if (e->out_local) shared_live_add_var(ctx, e->out_local, e->out_local->type);
    shared_live_collect_expr(ctx, e->object);
    shared_live_collect_expr(ctx, e->lhs);
    shared_live_collect_expr(ctx, e->rhs);
    shared_live_collect_expr(ctx, e->cond);
    shared_live_collect_expr(ctx, e->priority_arg);
    shared_live_collect_expr(ctx, e->lambda_body);
    for (int i = 0; i < e->args.count; i++) shared_live_collect_expr(ctx, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) shared_live_collect_expr(ctx, e->inits.items[i].value);
    if (e->block) shared_live_collect_stmt(ctx, e->block);
}

static void shared_live_collect_stmt(shared_live_ctx *ctx, const stmt *s)
{
    if (!s || ctx->overflow) return;
    if ((s->kind == S_VAR || s->kind == S_FOREACH || s->kind == S_PARALLEL) && s->type.kind != TY_VOID) {
        shared_live_add_var(ctx, s, s->type);
    }
    shared_live_collect_expr(ctx, s->value);
    shared_live_collect_expr(ctx, s->target);
    shared_live_collect_expr(ctx, s->cond);
    shared_live_collect_stmt(ctx, s->init);
    shared_live_collect_stmt(ctx, s->step);
    shared_live_collect_stmt(ctx, s->then_stmt);
    shared_live_collect_stmt(ctx, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) shared_live_collect_stmt(ctx, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            shared_live_collect_stmt(ctx, s->cases.items[i].body.items[k]);
        }
    }
}

static uint64_t shared_live_reads_stmt(const shared_live_ctx *ctx, const stmt *s);

static uint64_t shared_live_reads_expr(const shared_live_ctx *ctx, const expr *e)
{
    if (!e) return 0;
    uint64_t bits = 0;
    if (e->kind == E_NAME) {
        int idx = -1;
        if (e->bind == BIND_LOCAL) idx = shared_live_find(ctx, e->local);
        else if (e->bind == BIND_PARAM) idx = shared_live_find(ctx, e->param);
        else if (e->bind == BIND_FIELD && ctx->fn->owner && ctx->fn->owner->is_shared) idx = shared_live_find(ctx, ctx->fn);
        if (idx >= 0) bits |= UINT64_C(1) << idx;
    } else if (e->kind == E_THIS && ctx->fn->owner && ctx->fn->owner->is_shared) {
        const int idx = shared_live_find(ctx, ctx->fn);
        if (idx >= 0) bits |= UINT64_C(1) << idx;
    }
    bits |= shared_live_reads_expr(ctx, e->object);
    bits |= shared_live_reads_expr(ctx, e->lhs);
    bits |= shared_live_reads_expr(ctx, e->rhs);
    bits |= shared_live_reads_expr(ctx, e->cond);
    bits |= shared_live_reads_expr(ctx, e->priority_arg);
    bits |= shared_live_reads_expr(ctx, e->lambda_body);
    for (int i = 0; i < e->args.count; i++) bits |= shared_live_reads_expr(ctx, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) bits |= shared_live_reads_expr(ctx, e->inits.items[i].value);
    if (e->block) bits |= shared_live_reads_stmt(ctx, e->block);
    if (e->step) bits |= shared_live_reads_stmt(ctx, e->step);
    for (int i = 0; i < 2; i++) bits |= shared_live_reads_stmt(ctx, e->compare[i]);
    return bits;
}

static uint64_t shared_live_reads_stmt(const shared_live_ctx *ctx, const stmt *s)
{
    if (!s) return 0;
    uint64_t bits = 0;
    bits |= shared_live_reads_expr(ctx, s->value);
    bits |= shared_live_reads_expr(ctx, s->target);
    bits |= shared_live_reads_expr(ctx, s->cond);
    bits |= shared_live_reads_expr(ctx, s->property_set);
    bits |= shared_live_reads_expr(ctx, s->by);
    bits |= shared_live_reads_expr(ctx, s->offset);
    bits |= shared_live_reads_stmt(ctx, s->init);
    bits |= shared_live_reads_stmt(ctx, s->step);
    bits |= shared_live_reads_stmt(ctx, s->then_stmt);
    bits |= shared_live_reads_stmt(ctx, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) bits |= shared_live_reads_stmt(ctx, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            bits |= shared_live_reads_stmt(ctx, s->cases.items[i].body.items[k]);
        }
    }
    return bits;
}

static expr *shared_path_again(const expr *e)
{
    if (!e) return NULL;
    expr *const again = NEW(expr);
    *again = *e;
    again->object = shared_path_again(e->object);
    again->lhs = shared_path_again(e->lhs);
    again->rhs = shared_path_again(e->rhs);
    return again;
}

// `x = x.Copy()` (renews_itself in check.c), where no local has the object after it: only done where a place has it, as
// Godot's packed arrays and a language's `+=` of a list do. Places are counted (purr/store.h), `x` with them unless it's a
// local itself. Not for objects that say which they are (key_objects): this machine may know of fewer places than another.
static void copy_if_shared(shared_live_ctx *ctx, stmt *s, const bool local)
{
    stmt *const copies = NEW(stmt);
    *copies = *s;
    copies->renews = false;
    expr *const others = NEW(expr);
    others->kind = E_BINARY;
    others->at = others->end = s->at;
    others->op = T_NE;
    others->lhs = shared_path_again(s->target);
    others->rhs = shared_path_again(s->target);
    others->type = (type){TY_BOOL, NULL};
    others->others = local ? 1 : 2;
    memset(s, 0, sizeof *s);
    s->kind = S_IF;
    s->at = copies->at;
    s->cond = others;
    s->then_stmt = copies;
    ctx->renews = true;
}

// The code `to` runs while objects of `types` are held by code that isn't its own
static void shared_live_call(shared_live_ctx *ctx, decl *to, const comp_mask types)
{
    const comp_mask next = mask_or(to->shared_caller_live, types);
    if (mask_eq(next, to->shared_caller_live)) return;
    to->shared_caller_live = next;
    ctx->changed = true;
}

// Every call in code a call runs in its own turn, whose variables aren't followed here
static void shared_live_block(shared_live_ctx *ctx, const stmt *s);

static void shared_live_block_expr(shared_live_ctx *ctx, const expr *e)
{
    if (!e) return;
    if (e->method) shared_live_call(ctx, e->method, shared_every);
    shared_live_block_expr(ctx, e->object);
    shared_live_block_expr(ctx, e->lhs);
    shared_live_block_expr(ctx, e->rhs);
    shared_live_block_expr(ctx, e->cond);
    shared_live_block_expr(ctx, e->priority_arg);
    shared_live_block_expr(ctx, e->lambda_body);
    for (int i = 0; i < e->args.count; i++) shared_live_block_expr(ctx, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) shared_live_block_expr(ctx, e->inits.items[i].value);
    shared_live_block(ctx, e->block);
    shared_live_block(ctx, e->step);
    for (int i = 0; i < 2; i++) shared_live_block(ctx, e->compare[i]);
}

static void shared_live_block(shared_live_ctx *ctx, const stmt *s)
{
    if (!s) return;
    if (s->operator_decl) shared_live_call(ctx, s->operator_decl, shared_every);
    shared_live_block_expr(ctx, s->value);
    shared_live_block_expr(ctx, s->target);
    shared_live_block_expr(ctx, s->cond);
    shared_live_block_expr(ctx, s->property_set);
    shared_live_block_expr(ctx, s->by);
    shared_live_block_expr(ctx, s->offset);
    shared_live_block(ctx, s->init);
    shared_live_block(ctx, s->step);
    shared_live_block(ctx, s->then_stmt);
    shared_live_block(ctx, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) shared_live_block(ctx, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) shared_live_block_expr(ctx, s->cases.items[i].labels.items[k]);
        for (int k = 0; k < s->cases.items[i].body.count; k++) shared_live_block(ctx, s->cases.items[i].body.items[k]);
    }
}

// Tells each function `e` calls what's held while it runs: the variables live then, and what the rest of the
// expression around the call has worked out and waits with (`beside`)
static void shared_live_note_calls(shared_live_ctx *ctx, const expr *e, const uint64_t live_bits, const comp_mask beside)
{
    if (!e) return;
    if (e->method) shared_live_call(ctx, e->method, mask_or(shared_live_types(ctx, live_bits), beside));
    if (e->block || e->lambda || e->step) {
        shared_live_block_expr(ctx, e);
        return;
    }
    VEC(const expr *) parts = {0};
    const expr *own[] = {e->object, e->lhs, e->rhs, e->cond, e->priority_arg};
    for (size_t i = 0; i < sizeof own / sizeof own[0]; i++) if (own[i]) vec_push(parts, own[i]);
    for (int i = 0; i < e->args.count; i++) vec_push(parts, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) vec_push(parts, e->inits.items[i].value);
    for (int i = 0; i < parts.count; i++) {
        comp_mask around = beside;
        for (int k = 0; k < parts.count; k++) if (k != i) around = mask_or(around, shared_types_met(parts.items[k]));
        shared_live_note_calls(ctx, parts.items[i], live_bits, around);
    }
    for (int i = 0; i < 2; i++) shared_live_block(ctx, e->compare[i]);
}

static void shared_live_note_calls_expr(shared_live_ctx *ctx, const expr *e, const uint64_t live_bits)
{
    shared_live_note_calls(ctx, e, live_bits, mask_none());
}

static uint64_t shared_live_stmt(shared_live_ctx *ctx, stmt *s, const uint64_t live_out,
                                 const uint64_t break_live, const uint64_t cont_live, const bool active)
{
    if (!s) return live_out;
    switch (s->kind) {
    case S_BLOCK: {
        uint64_t live = live_out;
        for (int i = s->stmts.count - 1; i >= 0; i--) {
            live = shared_live_stmt(ctx, s->stmts.items[i], live, break_live, cont_live, active);
        }
        return live;
    }
    case S_VAR: {
        uint64_t live = live_out;
        const int idx = shared_live_find(ctx, s);
        if (idx >= 0) live &= ~(UINT64_C(1) << idx);
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, live | rd);
        return live | rd;
    }
    case S_ASSIGN: {
        uint64_t live = live_out;
        const bool kills_local = s->op == T_ASSIGN && s->target && s->target->kind == E_NAME
            && (s->target->bind == BIND_LOCAL || s->target->bind == BIND_PARAM);
        if (kills_local) {
            const int idx = shared_live_find(ctx, s->target->bind == BIND_LOCAL
                                             ? (const void *)s->target->local : (const void *)s->target->param);
            if (idx >= 0) live &= ~(UINT64_C(1) << idx);
        }
        if (active && ctx->mark && s->op == T_ASSIGN && s->target && s->target->type.kind == TY_STRUCT
            && s->target->type.decl && s->target->type.decl->is_shared && s->target->type.decl->shared_index >= 0
            && is_world_stored_place(s->target) && !ctx->fn->is_async) {
            const comp_mask live_after = shared_live_types(ctx, live_out);
            s->shared_free_now = !mask_has(live_after, s->target->type.decl->shared_index) && !shared_holds_task(s->target->type.decl, 0);
        }
        const uint64_t rd_val = shared_live_reads_expr(ctx, s->value);
        const uint64_t rd_tgt = kills_local ? 0 : shared_live_reads_expr(ctx, s->target);
        if (active && ctx->record_calls) {
            const comp_mask met = mask_or(shared_types_met(s->value), shared_types_met(s->target));
            shared_live_note_calls(ctx, s->value, live | rd_val | rd_tgt, kills_local ? mask_none() : shared_types_met(s->target));
            if (!kills_local) shared_live_note_calls(ctx, s->target, live | rd_val | rd_tgt, shared_types_met(s->value));
            if (s->operator_decl) shared_live_call(ctx, s->operator_decl, mask_or(shared_live_types(ctx, live | rd_val | rd_tgt), met));
            shared_live_note_calls(ctx, s->property_set, live | rd_val | rd_tgt, met);
        }
        if (active && ctx->mark && s->renews && !ctx->fn->is_async && !local_side(ctx->fn) && !s->target->type.decl->key_field
            && (kills_local || is_world_stored_place(s->target))
            && !mask_has(shared_live_types(ctx, live), s->target->type.decl->shared_index)) copy_if_shared(ctx, s, kills_local);
        return live | rd_val | rd_tgt;
    }
    case S_EXPR: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, live_out | rd);
        return live_out | rd;
    }
    case S_RETURN:
    case S_FAIL: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, rd);
        return rd;
    }
    case S_BREAK:
        return break_live;
    case S_CONTINUE:
        return cont_live;
    case S_IF: {
        const uint64_t lt = shared_live_stmt(ctx, s->then_stmt, live_out, break_live, cont_live, active);
        const uint64_t le = s->else_stmt ? shared_live_stmt(ctx, s->else_stmt, live_out, break_live, cont_live, active) : live_out;
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, lt | le | rd);
        return lt | le | rd;
    }
    case S_SWITCH: {
        uint64_t in = 0;
        bool has_default = false;
        for (int i = 0; i < s->cases.count; i++) {
            for (int l = 0; l < s->cases.items[i].labels.count; l++) {
                if (!s->cases.items[i].labels.items[l]) has_default = true;
            }
            uint64_t clive = live_out;
            for (int k = s->cases.items[i].body.count - 1; k >= 0; k--) {
                clive = shared_live_stmt(ctx, s->cases.items[i].body.items[k], clive, live_out, cont_live, active);
            }
            in |= clive;
        }
        if (!has_default) in |= live_out;
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond) | shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) {
            shared_live_note_calls_expr(ctx, s->cond, in | rd);
            shared_live_note_calls_expr(ctx, s->value, in | rd);
        }
        return in | rd;
    }
    case S_WHILE: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        uint64_t header = live_out | rd;
        for (int iter = 0; iter < 66; iter++) {
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, header, live_out, header, false);
            const uint64_t next = live_out | rd | body_in;
            if (next == header) break;
            header = next;
        }
        if (active) {
            (void)shared_live_stmt(ctx, s->then_stmt, header, live_out, header, true);
            if (ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, header);
        }
        return header;
    }
    case S_FOR: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        uint64_t cond_in = live_out | rd;
        uint64_t step_in = cond_in;
        for (int iter = 0; iter < 66; iter++) {
            step_in = s->step ? shared_live_stmt(ctx, s->step, cond_in, live_out, cond_in, false) : cond_in;
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, step_in, live_out, step_in, false);
            const uint64_t next = live_out | rd | body_in;
            if (next == cond_in) break;
            cond_in = next;
        }
        if (active) {
            if (s->step) (void)shared_live_stmt(ctx, s->step, cond_in, live_out, cond_in, true);
            (void)shared_live_stmt(ctx, s->then_stmt, step_in, live_out, step_in, true);
            if (ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, cond_in);
        }
        return s->init ? shared_live_stmt(ctx, s->init, cond_in, break_live, cont_live, active) : cond_in;
    }
    case S_FOREACH:
    case S_PARALLEL: {
        const int idx = shared_live_find(ctx, s);
        const uint64_t kill_mask = idx >= 0 ? ~(UINT64_C(1) << idx) : ~UINT64_C(0);
        uint64_t header = live_out;
        const comp_mask outer = ctx->held;
        ctx->held = mask_or(outer, shared_types_met(s->value));
        for (int iter = 0; iter < 66; iter++) {
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, header, live_out, header, false) & kill_mask;
            const uint64_t next = live_out | body_in;
            if (next == header) break;
            header = next;
        }
        if (active) (void)shared_live_stmt(ctx, s->then_stmt, header, live_out, header, true);
        ctx->held = outer;
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, header | rd);
        return header | rd;
    }
    }
    return live_out;
}

static bool shared_run_liveness_decl(decl *d, const bool record_calls, const bool mark)
{
    if (!d || !d->body) return false;
    shared_live_ctx ctx = {.fn = d, .record_calls = record_calls, .mark = mark};
    if (d->is_virtual || d->is_override || d->is_async || d->written_in) ctx.overflow = true;
    if (d->is_virtual || d->is_override) ctx.held = shared_every; // (Who calls it may call it by the name of what it's in place of)
    if (d->owner && d->owner->is_shared) {
        shared_live_add_var(&ctx, d, (type){TY_STRUCT, d->owner});
    }
    for (int p = 0; p < d->params.count; p++) {
        const param *pa = &d->params.items[p];
        if (pa->type.kind != TY_COMPONENT && pa->type.kind != TY_SINGLETON
            && pa->type.kind != TY_WORLD && pa->type.kind != TY_QUERY
            && pa->mode != PARAM_MUT && !pa->is_out) {
            shared_live_add_var(&ctx, pa, pa->type);
        }
    }
    shared_live_collect_stmt(&ctx, d->body);
    (void)shared_live_stmt(&ctx, d->body, 0, 0, 0, true);
    return record_calls ? ctx.changed : ctx.renews;
}

// What each piece of code does to objects. Asked for once every function's code is known, for what goes by it before the
// code is changed (settle_row_loops, repeats.c, indexing.c), and again for the code as it will run
static void shared_effects(program *prog)
{
    prog->shared_structs.count = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        d->shared_index = -1;
        d->can_cycle = false;
        d->cycle_scc = -1;
        if (d->kind == DECL_STRUCT && d->is_shared) {
            if (prog->shared_structs.count == MAX_OBJECT_TYPES) {
                diag_error_rule(d->at, "too many types of objects; the limit is %d for now", MAX_OBJECT_TYPES);
                break;
            }
            d->shared_index = prog->shared_structs.count;
            vec_push(prog->shared_structs, d);
        }
    }
    if (!prog->shared_structs.count) return;
    prog->uses_shared = true;
    shared_prog = prog;
    uint64_t every[MAX_OBJECT_TYPES / 64] = {0};
    for (int i = 0; i < prog->shared_structs.count; i++) every[i / 64] |= (uint64_t)1 << (i % 64);
    shared_every = mask_of(every, MAX_OBJECT_TYPES / 64);
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == DECL_GENERIC_STRUCT) continue; // (Its code is each instance's own)
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            code->shared_reads = code->shared_writes = code->shared_allocs = code->shared_rcs = mask_none();
            code->shared_calls.count = 0;
            code->shared_fields.count = code->shared_changes.count = 0;
            code->shared_unknown = false;
            if (code->body) shared_walk_stmt(code, code->body);
            for (int p = 0; code->body && code->result.kind == TY_FAILABLE && p < code->params.count; p++) { // (What they hold where it fails first)
                if (code->params.items[p].is_out) shared_note_default(code, code->params.items[p].type);
            }
            if (code->kind == DECL_INPUT) {
                shared_walk_stmt(code, code->sanitize);
                shared_walk_stmt(code, code->extrapolate);
            }
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < prog->decls.count; i++) {
            decl *d = prog->decls.items[i];
            changed |= shared_take_calls(d);
            for (int k = 0; k < d->methods.count; k++) changed |= shared_take_calls(d->methods.items[k]);
        }
    }
    // An object that goes, as nothing has it any more, lets go of those it has, and of its text and lists
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            const comp_mask goes = shared_goes(code);
            if (!mask_any(goes)) continue;
            code->shared_rcs = goes;
            shared_add_heaps(code, goes);
        }
    }
}

// What the loop `loop`, in `code`'s code, does to objects, with what it calls does: as shared_* say it of a routine
void loop_objects(const decl *code, const stmt *loop, decl *found)
{
    *found = (decl){.kind = code->kind, .owner = code->owner, .is_view = code->is_view, .is_local = code->is_local};
    shared_walk_stmt(found, loop);
    (void)shared_take_calls(found);
}

static bool changes_any_object(const decl *m)
{
    return mask_any(m->shared_allocs) || mask_any(m->shared_rcs) || mask_any(m->shared_writes);
}

static bool reads_any_object(const decl *m) { return mask_any(m->shared_reads); }

// Whether a loop's steps change an object, make one, or change which places have one: each is counted by all of them,
// so its rows are gone through one after another
static bool rows_change_objects(const decl *code, const stmt *loop)
{
    if (!shared_prog || !shared_prog->uses_shared) return false;
    decl steps = {.kind = code->kind, .owner = code->owner, .is_view = code->is_view, .is_local = code->is_local};
    shared_steps = loop;
    shared_walk_stmt(&steps, loop->then_stmt);
    shared_steps = NULL;
    shared_take_calls(&steps);
    return changes_any_object(&steps);
}

// Which parallel loops of `code` have steps that do (stmt.changes_objects). A foreach over a grid is a plain one then.
static void settle_object_loops(program *prog, const decl *code, stmt *s)
{
    if (!s) return;
    if (s->parallel) s->changes_objects = rows_change_objects(code, s);
    if (s->changes_objects && s->kind == S_FOREACH) {
        s->parallel = false;
        prog->uses_text = true; // In order, it keeps where it is in the scratch area
    }
    for (int i = 0; i < s->stmts.count; i++) settle_object_loops(prog, code, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) settle_object_loops(prog, code, s->cases.items[i].body.items[k]);
    }
    settle_object_loops(prog, code, s->init);
    settle_object_loops(prog, code, s->step);
    settle_object_loops(prog, code, s->then_stmt);
    settle_object_loops(prog, code, s->else_stmt);
    if (s->value) settle_object_loops(prog, code, s->value->block);
}

// The types of the objects that fields of `d` hold and the fields of those, as views see them: what a list, a T? or a [Snap]
// field has is as the last tick left it, and what its own Interpolate gives is as that says
static void shared_held(const decl *d, comp_mask *held)
{
    if (d->interpolate || (d->value_of && d->value_of->interpolate)) return;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const type t = f->type;
        if (t.kind != TY_STRUCT || !t.decl || t.decl->optional_of || f->hidden || f->is_local || field_snaps(f)) continue;
        if (t.decl->is_shared) {
            if (mask_has(*held, t.decl->shared_index)) continue;
            *held = mask_or(*held, mask_bit(t.decl->shared_index));
        }
        shared_held(t.decl, held);
    }
}

// Said where `d`'s own Interpolate, `own`, would be given an object the match has in another place too, as it was and as it is
static void refuse_own_way(const decl *own, const decl *d, const str name)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *in = &d->fields.items[i];
        if (!mask_any(shared_type_mask(in->type))) continue;
        diag_error_rule(own->at, "'" STR_FMT "' has its own Interpolate, which can't blend the object in '" STR_FMT "'", STR_ARG(name), STR_ARG(in->name));
        diag_note("give that type an Interpolate of its own");
        return;
    }
}

// What frames show, as shared_glides goes through it: the types a match's components and singletons hold (shared_held)
static comp_mask shown_held;

// A frame shows objects of `d` by their field `f` (or by all of them, NULL): between the match's last two ticks where that
// blends, as a component's does. One with its own Interpolate blends by all it has.
static void shared_glides(decl *d, const field *f)
{
    if (!mask_has(shown_held, d->shared_index)) return;
    const decl *own = d->value_of && d->value_of->interpolate ? d->value_of->interpolate : NULL;
    if (own && !d->glides) refuse_own_way(own, d, d->value_of->name);
    for (int i = 0; i < d->fields.count; i++) {
        field *in = &d->fields.items[i];
        if (in->hidden || in->glides || (f && !own && !str_eq(f->name, in->name))) continue;
        if (own || (!field_snaps(in) && type_blends(in->type))) in->glides = d->glides = true;
    }
}

// Whether this machine's own state keeps objects, or code of its own makes or changes some, or reads the game's constants,
// which are the match's where there is one
static bool shared_local_code(const program *prog, const decl *d)
{
    return local_side(d) && (changes_any_object(d) || (prog->object_constants && mask_has(d->shared_reads, prog->object_constants->shared_index)));
}

static bool shared_has_local(const program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        const bool state = d->is_local && (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON || d->kind == DECL_EVENT);
        if (state && mask_any(shared_decl_fields_mask(d))) return true;
        if (shared_local_code(prog, d)) return true;
        for (int k = 0; k < d->methods.count; k++) if (shared_local_code(prog, d->methods.items[k])) return true;
    }
    for (int i = 0; i < prog->local_parts.count; i++) if (mask_any(shared_decl_fields_mask(prog->local_parts.items[i]))) return true;
    return false;
}

#include "objects_apart.inc"
#include "objects_alone.inc"

typedef VEC(const decl *) shared_walked;

// What `code`, which a frame runs, reads of objects, with the functions it calls
static void shared_shows(const decl *code, shared_walked *walked)
{
    for (int i = 0; i < walked->count; i++) if (walked->items[i] == code) return;
    vec_push(*walked, code);
    for (int i = 0; code->shared_unknown && i < shared_prog->shared_structs.count; i++) shared_glides(shared_prog->shared_structs.items[i], NULL);
    for (int i = 0; i < code->shared_fields.count; i++) shared_glides((decl *)code->shared_fields.items[i].of, code->shared_fields.items[i].field);
    for (int i = 0; i < code->shared_calls.count; i++) shared_shows(code->shared_calls.items[i], walked);
}

static void analyze_shared_structs(program *prog)
{
    shared_effects(prog);
    if (!prog->uses_shared) return;
    prog->local_objects = shared_has_local(prog);
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        settle_object_loops(prog, d, d->body);
        for (int k = 0; k < d->methods.count; k++) settle_object_loops(prog, d->methods.items[k], d->methods.items[k]->body);
    }

    // What frames show between two ticks: what the views read, and all another program is given (purrc --embed)
    shown_held = mask_none();
    for (int i = 0; i < prog->components.count; i++) if (!prog->components.items[i]->is_local) shared_held(prog->components.items[i], &shown_held);
    for (int i = 0; i < prog->singletons.count; i++) if (!prog->singletons.items[i]->is_local) shared_held(prog->singletons.items[i], &shown_held);
    for (int i = 0; i < prog->decls.count; i++) { // (One that only hands them on is given them as they are now)
        const decl *d = prog->decls.items[i];
        if (d->interpolate && !d->is_shared && !d->is_local && mask_any(d->interpolate->shared_reads)) refuse_own_way(d->interpolate, d, d->name);
    }
    shared_walked walked = {0};
    for (int i = 0; i < prog->views.count; i++) shared_shows(prog->views.items[i], &walked);
    for (int i = 0; prog->embedding && i < prog->shared_structs.count; i++) shared_glides(prog->shared_structs.items[i], NULL);

    // Static cycle-capability analysis:
    // Build directed reference graph A -> B (any field of A holds B at any depth)
    // and compute transitive reachability. Type A can form a cycle iff A reaches A
    // in >= 1 hops; types A and B are in the same SCC iff A reaches B and B reaches A.
    const int n = prog->shared_structs.count;
    comp_mask *reach = arena_alloc((size_t)n * sizeof *reach);
    for (int a = 0; a < n; a++) {
        reach[a] = shared_decl_fields_mask(prog->shared_structs.items[a]);
    }
    bool rchanged = true;
    while (rchanged) {
        rchanged = false;
        for (int a = 0; a < n; a++) {
            comp_mask cur = reach[a];
            for (int b = 0; b < n; b++) {
                if (mask_has(cur, b)) cur = mask_or(cur, reach[b]);
            }
            if (!mask_eq(cur, reach[a])) {
                reach[a] = cur;
                rchanged = true;
            }
        }
    }
    for (int a = 0; a < n; a++) {
        decl *da = prog->shared_structs.items[a];
        prog->objects_glide |= da->glides;
        da->leads_to_gliding = da->glides;
        if (mask_has(reach[a], a)) {
            da->can_cycle = true;
            prog->uses_cycles = true;
        }
    }
    for (bool more = prog->objects_glide; more;) {
        more = false;
        for (int a = 0; a < n; a++) {
            decl *da = prog->shared_structs.items[a];
            for (int i = 0; i < da->fields.count && !da->leads_to_gliding && mask_has(shown_held, a); i++) {
                if (da->fields.items[i].hidden || field_snaps(&da->fields.items[i]) || !type_leads_to_gliding(da->fields.items[i].type)) continue;
                da->leads_to_gliding = more = true;
            }
        }
    }
    // Which types make a ring together, numbered with those that hold others first: the store looks for rings in that order
    for (int scc = 0, a = 0; a < n; a++) {
        const decl *da = prog->shared_structs.items[a];
        bool next = da->can_cycle && da->cycle_scc < 0;
        for (int b = 0; next && b < n; b++) {
            const decl *db = prog->shared_structs.items[b];
            next = !db->can_cycle || db->cycle_scc >= 0 || !mask_has(reach[b], a) || mask_has(reach[a], b);
        }
        if (!next) continue;
        for (int b = 0; b < n; b++) {
            if (mask_has(reach[a], b) && mask_has(reach[b], a)) prog->shared_structs.items[b]->cycle_scc = scc;
        }
        scc++;
        a = -1; // One before it may only have waited for this
    }

    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int p = 0; p < d->params.count; p++) {
            const param *pa = &d->params.items[p];
            if (pa->type.kind != TY_COMPONENT && pa->type.kind != TY_SINGLETON) {
                d->shared_locals = mask_or(d->shared_locals, shared_type_mask(pa->type));
            }
        }
        for (int m = 0; m < d->methods.count; m++) {
            decl *md = d->methods.items[m];
            for (int p = 0; p < md->params.count; p++) {
                md->shared_locals = mask_or(md->shared_locals, shared_type_mask(md->params.items[p].type));
            }
        }
    }
    whose_check(prog);
    key_objects(prog);
    // Interprocedural backward liveness for `stmt.shared_free_now`.
    bool lchanged = true;
    while (lchanged) {
        lchanged = false;
        for (int i = 0; i < prog->decls.count; i++) {
            decl *d = prog->decls.items[i];
            if (d->body) lchanged |= shared_run_liveness_decl(d, true, false);
            for (int m = 0; m < d->methods.count; m++) {
                if (d->methods.items[m]->body) lchanged |= shared_run_liveness_decl(d->methods.items[m], true, false);
            }
        }
    }
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->body) prog->renews |= shared_run_liveness_decl(d, false, true);
        for (int m = 0; m < d->methods.count; m++) {
            if (d->methods.items[m]->body) prog->renews |= shared_run_liveness_decl(d->methods.items[m], false, true);
        }
    }
    for (int i = 0; i < prog->systems.count; i++) {
        plan_shared_gather(prog, prog->systems.items[i]);
        plan_shared_alloc_gather(prog, prog->systems.items[i]);
        plan_objects_alone(prog, prog->systems.items[i]);
    }
}
