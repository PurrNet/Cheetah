// Visibility policies are match values. Only group-directory changes need an
// implicit match capability; changing a Visibility value uses ordinary `mut`.
static bool visibility_owner(const checker *c, const expr *object, const char *name)
{
    return object->kind == E_NAME && str_eq_c(object->name, name)
        && !find_local(c, object->name) && !find_param(c, object->name)
        && !field_in_scope(c, object->name);
}

static bool visibility_typed_receiver(checker *c, const expr *object)
{
    if (object->kind != E_NAME) return false;
    const stmt *local = find_local(c, object->name);
    const param *parameter = local ? NULL : find_param(c, object->name);
    const type value = local ? local->type : parameter ? parameter->type : T_ERR;
    return value.kind == TY_COMPONENT && value.decl == c->prog->visibility;
}

// `*logged`: a group's audience set by a per-entity system's own code, outside its parallel loops' steps and the
// blocks it hands to functions. Nothing of a system reads the directory back (its code can only change it), so where
// its rows go to threads in runs (system_heap_runs) they log what they set and its `done` sets it, in its entities'
// order (VISIBILITY_LOGGED): the directory comes out as one thread leaves it. Anything else of a system that changes
// the directory keeps its rows in order, as it did.
static bool visibility_match(checker *c, const expr *e, const bool set, bool *logged)
{
    *logged = false;
    if (c->in_input || (!c->system && !c->method)) {
        diag_error(e->at, "only match code can change visibility groups");
        return false;
    }
    if (inherits(c)) {
        note_act(c, false, e->at, "changes visibility groups", false, true);
    } else if (in_async_function(c)) {
        if (!note_task_side(c, TASK_MATCH, e->at)) return false;
    } else if (c->method || local_code(c)) {
        diag_error(e->at, "only match code can change visibility groups");
        return false;
    }
    decl *sys = c->system;
    if (set && sys && sys->kind == DECL_SYSTEM && !c->method && sys->per_entity && !sys->is_view && !sys->is_handler && !c->parallel
        && !c->block_depth && !c->prog->shards) {
        // The shared directory is in the match's own heap; what its rows set there is set from their log
        if (!sys->writes_text) {
            sys->writes_text_at = e->at;
            sys->writes_text_at_logged = true; // ...until a write that does keep its rows in order (note_heap_writer)
        }
        sys->writes_text = true;
        sys->sets_groups = true;
        note_heap_owner(sys, NULL);
        *logged = true;
        return true;
    }
    note_text_write(c, true, e->at, NULL, true); // The shared directory is in the match's own heap.
    return true;
}

// Checks an argument of a call on Visibility or an Audience, which takes a `want`.
static void check_visibility_arg(checker *c, expr *e, const int index, const type want)
{
    expr *arg = e->args.items[index];
    const type got = check_expr_want(c, arg, want);
    if (!type_assignable(want, got))
        diag_error(arg->at, "'" STR_FMT "' takes %s, not %s", STR_ARG(e->name), type_name(want), type_name(got));
    vec_push(e->arg_want, want);
}

static type check_visibility_static(checker *c, expr *e)
{
    program *prog = c->prog;
    const bool audience = visibility_owner(c, e->object, "Audience");
    ensure_visibility(prog);
    if (e->type_arg.len) {
        diag_error(e->type_arg_at, "this call takes no type in '<>'");
        return T_ERR;
    }
    const type audiences = {TY_STRUCT, prog->audience}, groups = {TY_STRUCT, prog->visibility_group};
    type result = T_VOID_;
    int count = 0;
    type first = T_ERR, second = T_ERR;
    if (audience && str_eq_c(e->name, "Only")) {
        count = 1; first = (type){TY_PLAYER, NULL}; result = audiences;
        e->c_callee = "purr_audience_only";
    } else if (audience && str_eq_c(e->name, "From")) {
        count = 1; first = list_of(prog, (type){TY_PLAYER, NULL}); result = audiences;
        e->c_callee = "purr_audience_from";
    } else if (!audience && str_eq_c(e->name, "CreateGroup")) {
        count = 1; first = audiences; result = groups;
        e->c_callee = "purr_visibility_create_group";
    } else if (!audience && str_eq_c(e->name, "Set")) {
        count = 2; first = groups; second = audiences;
        e->c_callee = "purr_visibility_set_group";
    } else if (!audience && str_eq_c(e->name, "DestroyGroup")) {
        count = 1; first = groups;
        e->c_callee = "purr_visibility_destroy_group";
    } else if (!audience && str_eq_c(e->name, "IsClientHidden")) {
        count = 1; first = groups; result = T_BOOL_;
        e->c_callee = "purr_visibility_group_client_hidden";
    } else {
        diag_error(e->at, audience ? "Audience has All, None, Only(player) and From(players)"
                                  : "Visibility has CreateGroup(audience), Set(group, audience) and DestroyGroup(group)");
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        return T_ERR;
    }
    refuse_arg_names(e, result);
    if (e->args.count != count) {
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        diag_error(e->at, "'" STR_FMT "' takes %d argument%s", STR_ARG(e->name), count, count == 1 ? "" : "s");
        return T_ERR;
    }
    e->arg_want.count = 0;
    for (int i = 0; i < count; i++) check_visibility_arg(c, e, i, i ? second : first);
    const bool group_hidden = !audience && str_eq_c(e->name, "IsClientHidden");
    bool logged = false;
    if (!audience && !group_hidden && !visibility_match(c, e, str_eq_c(e->name, "Set"), &logged)) return T_ERR;
    if (!audience && !group_hidden) note_changes_visibility(c);
    e->visibility_operation = (audience || group_hidden) ? 0 : VISIBILITY_WORLD | VISIBILITY_MUT | (logged ? VISIBILITY_LOGGED : 0u);
    e->call = CALL_VISIBILITY;
    return result;
}

static type check_visibility_method(checker *c, expr *e, const type object)
{
    program *prog = c->prog;
    ensure_visibility(prog);
    refuse_arg_names(e, T_VOID_);
    const bool audience = object.decl == prog->audience;
    const bool reset = str_eq_c(e->name, "Reset");
    const bool contains = str_eq_c(e->name, "Contains");
    e->visibility_operation = VISIBILITY_RECEIVER;
    e->arg_want.count = 0;
    if (audience) {
        const bool add = str_eq_c(e->name, "Add"), remove = str_eq_c(e->name, "Remove");
        if ((!add && !remove && !contains) || e->type_arg.len || e->args.count != 1) {
            diag_error(e->at, "an Audience has Add(player), Remove(player) and Contains(player)");
            for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
            return T_ERR;
        }
        const type player = {TY_PLAYER, NULL};
        // teams[k].Add(player): one kept in a list or a map, changed where it is (as check_expr has rows[i].x)
        const expr *in = e->object->kind == E_INDEX ? e->object->object : NULL;
        if (in && in->type.decl && (in->type.kind == TY_LIST || in->type.kind == TY_MAP) && builds(prog)) in->type.decl->paths = true;
        check_visibility_arg(c, e, 0, player);
        e->c_callee = add ? "purr_audience_add" : remove ? "purr_audience_remove" : "purr_audience_contains";
    } else {
        if ((!reset && !str_eq_c(e->name, "Set")) || !e->type_arg.len || e->args.count != (reset ? 0 : 1)) {
            diag_error(e->at, "Visibility works on a whole component: Set<Inventory>(group or audience), or "
                       "Reset<Inventory>()");
            for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
            return T_ERR;
        }
        decl *component = find_type(c, e->type_arg, e->type_arg_at);
        if (!component || component->kind != DECL_COMPONENT || component->is_scene || component == prog->visibility) {
            diag_error(e->type_arg_at, "a visibility override needs an ordinary component, not a scene or Visibility");
            return T_ERR;
        }
        if (component->is_local) {
            diag_error(e->type_arg_at, "Visibility only works on match components, not local ones");
            return T_ERR;
        }
        component_placement(prog, component, false, e->type_arg_at);
        e->type_decl = component;
        note_touches(c, bit(component), NULL);
        note_changes_visibility(c);
        // Who may have an entity's Transform decides where a recipient's hierarchy is cut: any entity's is asked for
        if (is_transform(prog, component)) record_transform(c, NULL, false, e->at, reset ? "Visibility's Reset<Transform>" : "Visibility's Set<Transform>");
        if (builds(prog)) component->visibility_optional = true;
        e->visibility_operation |= VISIBILITY_COMPONENT;
        if (!reset) {
            const type value = check_expr(c, e->args.items[0]);
            if (value.kind != TY_ERROR && !(value.kind == TY_STRUCT && (value.decl == prog->audience || value.decl == prog->visibility_group))) {
                diag_error(e->args.items[0]->at, "a component's visibility is an Audience or a VisibilityGroup, not %s", type_name(value));
                return T_ERR;
            }
            vec_push(e->arg_want, value);
            e->c_callee = value.decl == prog->audience ? "purr_visibility_set_audience" : "purr_visibility_set_component_group";
        } else e->c_callee = "purr_visibility_reset";
    }
    if (!contains) {
        if (!check_writable(c, e->object, NULL, NULL)) return T_ERR;
        e->visibility_operation |= VISIBILITY_MUT;
        if (!audience) note_text_write(c, true, e->at, NULL, true);
    }
    e->call = CALL_VISIBILITY;
    return contains ? T_BOOL_ : T_VOID_;
}

// [Secret] keeps a command to the server in a match that hides state: no player runs it, whatever its code uses. It
// says nothing of a match that hides nothing, where every machine has all the state and runs everything.
static void check_secret_attribute(decl *d, const attribute *attr)
{
    if (d->kind != DECL_EVENT || !d->is_command) {
        diag_error(attr->at, "Secret only works on commands, not '" STR_FMT "'", STR_ARG(d->name));
        diag_note("put it before a command: '[Secret] command(int code) SetCode(PlayerID sender) { ... }'. To keep a "
                  "component's values from players, call Visibility's Set<T>");
        return;
    }
    if (attr->values.count > 0 || attr->args.count > 0) {
        diag_error(attr->at, "Secret takes no arguments: '[Secret]'");
        return;
    }
    if (d->secret_at.line) {
        diag_error(attr->at, "'" STR_FMT "' can only have one Secret attribute", STR_ARG(d->name));
        return;
    }
    d->secret = true;
    d->secret_at = attr->at;
}

typedef VEC(decl *) reached_code;

// The calls of the program by the code that makes them, each code's in the order it makes them
typedef struct code_call {
    const decl *from;
    int at;
    decl *to;
} code_call;

typedef VEC(code_call) code_calls;

static int by_caller(const void *a, const void *b)
{
    const code_call *x = a, *y = b;
    if (x->from != y->from) return (uintptr_t)x->from < (uintptr_t)y->from ? -1 : 1;
    return x->at < y->at ? -1 : x->at > y->at;
}

static void code_reaches(reached_code *all, decl *code)
{
    for (int i = 0; i < all->count; i++) {
        if (all->items[i] == code) return;
    }
    vec_push(*all, code);
}

// The scenes some filters ask of, as the components they are
static comp_mask scenes_asked(const scene_filters *f)
{
    comp_mask asked = mask_none();
    for (int i = 0; i < f->in.count; i++) asked = mask_or(asked, mask_bit(f->in.items[i]->index));
    for (int i = 0; i < f->out.count; i++) asked = mask_or(asked, mask_bit(f->out.items[i]->index));
    return asked;
}

// What the code in `all`, and all it leads to in the match, uses of an entity's components: what it calls and starts,
// the handlers of the events it sends, and Spawned's and EarlySpawned's of what it makes. Into the `client_uses` and
// `client_beyond` of `of`, whose own code `all` starts with, up to code that changes who sees what: `of` is then the
// server's alone, as what it goes by can be what it hides.
static void settle_reached(const program *prog, const code_calls *calls, decl *of, reached_code all)
{
    const int own = all.count;
    for (int k = 0; k < all.count && !of->server_only; k++) {
        const decl *code = all.items[k];
        comp_mask uses = code->touches, beyond = code->touches_beyond;
        bool changes = code->changes_visibility;
        if (code->kind == DECL_SYSTEM) uses = mask_or(uses, mask_or(code->need_mask, code->without_mask));
        beyond = mask_or(beyond, scenes_asked(&code->scenes)); // (Of the entity's scene, which is another entity)
        for (int j = 0; j < code->params.count; j++) {
            const param *p = &code->params.items[j];
            if (p->type.kind == TY_COMPONENT && p->type.decl) {
                if (p->type.decl->index >= 0 && (code->kind == DECL_SYSTEM || p->task_ref)) uses = mask_or(uses, mask_bit(p->type.decl->index));
                changes |= p->type.decl == prog->visibility && p->mode == PARAM_MUT;
            } else if (p->type.kind == TY_QUERY) {
                beyond = mask_or(beyond, mask_or(p->query_need_mask, p->query_without_mask));
                beyond = mask_or(beyond, scenes_asked(&p->query_scenes));
                for (int q = 0; q < p->query.count; q++) {
                    const param *row = &p->query.items[q];
                    if (row->type.kind == TY_COMPONENT && row->type.decl && row->type.decl->index >= 0) {
                        beyond = mask_or(beyond, mask_bit(row->type.decl->index));
                    }
                }
            }
        }
        for (int m = 0; m < code->makes.count; m++) {
            const comp_mask made = code->makes.items[m];
            for (int h = 0; h < prog->handlers.count; h++) {
                decl *handler = prog->handlers.items[h];
                if (handler->is_local || (handler->event != prog->spawned && handler->event != prog->early_spawned)) continue;
                if (mask_subset(handler->need_mask, made) && !mask_intersects(handler->without_mask, made)) code_reaches(&all, handler);
            }
        }
        if (k >= own) beyond = mask_or(beyond, uses); // (Another entity's, for all its code says)
        of->client_uses = mask_or(of->client_uses, mask_or(uses, beyond));
        of->client_beyond = mask_or(of->client_beyond, beyond);
        if (changes) {
            sb why = {0};
            if (k < own) sb_put(&why, "its code changes who sees what");
            else sb_printf(&why, "it leads to '" STR_FMT "', which changes who sees what", STR_ARG(code->name));
            of->server_only = true;
            of->server_why = why.data;
        }
        for (int e = 0; e < code->sent_events.count; e++) {
            for (int h = 0; h < prog->handlers.count; h++) {
                decl *handler = prog->handlers.items[h];
                if (!handler->is_local && handler->event == code->sent_events.items[e]) code_reaches(&all, handler);
            }
        }
        int first = 0;
        for (int end = calls->count; first < end;) {
            const int middle = first + (end - first) / 2;
            if ((uintptr_t)calls->items[middle].from < (uintptr_t)code) first = middle + 1;
            else end = middle;
        }
        for (; first < calls->count && calls->items[first].from == code; first++) code_reaches(&all, calls->items[first].to);
    }
}

// In a match that hides state, a player runs a command, or goes on with a coroutine, who has what it's about: its
// entity, and those a command names, with each component of theirs that its code uses (purr_game_command_runs,
// purr_wait_told_*). A command that changes who sees what is the server's alone, and so is a coroutine that does.
static void settle_client_runs(checker *c)
{
    program *prog = c->prog;
    if (!prog->visibility_state) return;
    bool any = false;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        any |= (d->kind == DECL_EVENT && d->is_command) || d->is_async;
    }
    if (!any) return;
    comp_mask denied = mask_none(); // The components some player's world may have an entity without
    for (int i = 0; i < prog->components.count; i++) {
        if (prog->components.items[i]->visibility_optional) denied = mask_or(denied, mask_bit(i));
    }
    code_calls calls = {0};
    for (int i = 0; i < c->calls.count; i++) {
        const call_site *site = &c->calls.items[i];
        const code_call call = {site->from, i, site->to};
        if (!site->to->is_extern) vec_push(calls, call);
    }
    if (calls.count) qsort(calls.items, (size_t)calls.count, sizeof *calls.items, by_caller);
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        const bool command = d->kind == DECL_EVENT && d->is_command;
        if (!command && !(d->is_async && (d->kind == DECL_SYSTEM ? !d->is_local : d->kind == DECL_FUNCTION && d->task_side != TASK_LOCAL))) continue;
        if (command && (d->secret || d == prog->prepared_ack)) {
            d->server_only = true;
            d->server_why = d->secret ? "it is [Secret]" : "it is the engine's own";
            continue;
        }
        reached_code all = {0};
        if (!command) code_reaches(&all, d);
        for (int h = 0; command && h < prog->handlers.count; h++) {
            if (prog->handlers.items[h]->event == d && !prog->handlers.items[h]->is_local) code_reaches(&all, prog->handlers.items[h]);
        }
        settle_reached(prog, &calls, d, all);
        d->client_uses = mask_and(d->client_uses, denied);
        d->client_beyond = mask_and(d->client_beyond, denied);
        int uses = 0;
        for (int k = 0; command && k < prog->components.count; k++) uses += mask_has(d->client_uses, k);
        if (uses > 64 && !d->server_only) { // What purr_game_command_runs tells apart
            d->server_only = true;
            d->server_why = "its code uses more than 64 components that are hidden from some players";
        }
    }
}
