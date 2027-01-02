// Worker boundaries contain owned CPU values, never bindings or resources.
// (One that holds others of itself, in a list say, isn't one: `depth`)
static bool worker_value_type(const type t, const int depth)
{
    if (depth > 128) return false;
    if (t.decl && (t.decl->callable || t.decl->asset_ref_of || t.decl->task_handle || t.decl->is_shared)) return false;
    switch (t.kind) {
    case TY_WORLD: case TY_QUERY: case TY_COMPONENT: case TY_SINGLETON:
    case TY_INPUT: case TY_RECORD: case TY_ACTION:
    case TY_RESIDENT: case TY_GRID: case TY_MESH: return false;
    case TY_UNITY_MESH: case TY_UNITY_MATERIAL: case TY_UNITY_CLIP: return false;
    case TY_STRUCT: case TY_EVENT: case TY_ARRAY: case TY_LIST: case TY_MAP:
    case TY_SET: case TY_OPTIONAL: case TY_FAILABLE:
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (!worker_value_type(t.decl->fields.items[i].type, depth + 1)) return false;
        }
        return true;
    default: return true;
    }
}

// Whether a value of `t` holds an event, which another program neither gives nor reads as a value: the one thing a
// worker takes and returns that an `[Embed]` worker can't (what its own rules refuse, a grid in a struct among it, has
// their errors).
static bool worker_embed_event_in(const type t, type_walk *been)
{
    switch (t.kind) {
    case TY_EVENT: return true;
    case TY_OPTIONAL: case TY_FAILABLE: case TY_STRUCT: case TY_ARRAY: case TY_LIST: case TY_MAP: case TY_SET:
        if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return false;
        if (!type_walk_new(been, t.decl)) return false;
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (worker_embed_event_in(t.decl->fields.items[i].type, been)) return true;
        }
        return false;
    default: return false;
    }
}

static bool worker_embed_event(const type t)
{
    type_walk been = {0};
    return worker_embed_event_in(t, &been);
}

static const char *worker_invalid_stmt(const stmt *s);

static const char *worker_invalid_expr(const expr *e)
{
    if (!e) return NULL;
    // (A long list constant is the pack's, and as fixed as the code: the worker binds the pack for it, as for build code's)
    if ((e->bind == BIND_ASSET && e->constant->kind != DECL_CONST) || e->asset_ref_value)
        return "read live assets. Read what it needs before starting the worker";
    const expr *children[] = {e->object, e->lhs, e->rhs, e->cond, e->priority_arg};
    for (size_t i = 0; i < sizeof children / sizeof *children; i++) {
        const char *error = worker_invalid_expr(children[i]);
        if (error) return error;
    }
    const char *error = worker_invalid_stmt(e->step);
    if (!error) error = worker_invalid_stmt(e->block);
    if (error) return error;
    for (int i = 0; i < e->args.count; i++) {
        error = worker_invalid_expr(e->args.items[i]);
        if (error) return error;
    }
    for (int i = 0; i < e->inits.count; i++) {
        error = worker_invalid_expr(e->inits.items[i].value);
        if (error) return error;
    }
    return NULL;
}

static const char *worker_invalid_stmt(const stmt *s)
{
    if (!s) return NULL;
    if (s->kind == S_VAR && s->type.kind == TY_GRID && !s->remade)
        return "keep a grid in a local. Use the grid parameter directly";
    const expr *values[] = {s->value, s->target, s->cond, s->by, s->offset};
    for (size_t i = 0; i < sizeof values / sizeof *values; i++) {
        const char *error = worker_invalid_expr(values[i]);
        if (error) return error;
    }
    const stmt *children[] = {s->init, s->step, s->then_stmt, s->else_stmt};
    for (size_t i = 0; i < sizeof children / sizeof *children; i++) {
        const char *error = worker_invalid_stmt(children[i]);
        if (error) return error;
    }
    for (int i = 0; i < s->stmts.count; i++) {
        const char *error = worker_invalid_stmt(s->stmts.items[i]);
        if (error) return error;
    }
    for (int i = 0; i < s->cases.count; i++) {
        for (int j = 0; j < s->cases.items[i].labels.count; j++) {
            const char *error = worker_invalid_expr(s->cases.items[i].labels.items[j]);
            if (error) return error;
        }
        for (int j = 0; j < s->cases.items[i].body.count; j++) {
            const char *error = worker_invalid_stmt(s->cases.items[i].body.items[j]);
            if (error) return error;
        }
    }
    return NULL;
}

// Two a developer's own code can come to, said in the host's words (host_words.h)
static const char worker_acts[] = "act", worker_rolls[] = "roll";

static const char *worker_effect(const decl *d)
{
    if (d->render_resources) return "access rendering resources";
    if (d->uses_io) return "access files or the network";
    if (d->frame_time || d->view_context) return "access frame services";
    if (d->reads_shard) return "read the current shard. Pass the value as an argument.";
    if (d->world_local || d->world_match || d->uses_this || d->world_uses.count) return "access a live world";
    if (d->acts[0] || d->acts[1] || d->starts_tasks || d->is_async) return worker_acts;
    if (d->rolls || d->reads_seed) return worker_rolls;
    if (d->borrows_asset_collections) return "access frame assets";
    return worker_invalid_stmt(d->body);
}

static void check_workers(const checker *c)
{
    for (int i = 0; i < c->prog->decls.count; i++) {
        decl *root = c->prog->decls.items[i];
        if (!root->is_worker) continue;
        if (!worker_value_type(root->result, 0)) diag_error_rule(root->at, "a worker can't return %s, only plain values",
                                                            type_name(root->result));
        for (int k = 0; k < root->params.count; k++) {
            const param *p = &root->params.items[k];
            if (p->given) continue; // Brought by a call, and refused there (given.inc)
            if (p->type.kind == TY_GRID ? holds_heap(p->type.decl->fields.items[0].type) : !worker_value_type(p->type, 0))
                diag_error_rule(p->at, "a worker can't take %s. Pass the data it needs instead", type_name(p->type));
        }
        VEC(const decl *) seen = {0};
        VEC(loc) by = {0}; // The worker's own call that comes to each
        vec_push(seen, root);
        vec_push(by, root->worker_at);
        for (int at = 0; at < seen.count; at++) {
            const decl *d = seen.items[at];
            const char *effect = worker_effect(d);
            if (effect) {
                const bool acts = effect == worker_acts, rolls = effect == worker_rolls;
                if (!acts && !rolls) diag_error_rule(root->worker_at, "local worker '" STR_FMT "' can't %s", STR_ARG(root->name), effect);
                else {
                    // What a function does it also does for its callers, so the worker's own call that brings it is looked for
                    loc said = by.items[at];
                    for (int k = 0; at == 0 && k < c->calls.count; k++) {
                        const call_site *site = &c->calls.items[k];
                        if (site->from != root || site->to->is_extern || worker_effect(site->to) != effect) continue;
                        said = site->call->at;
                        break;
                    }
                    if (diag_host_of(root->worker_at) == DIAG_HOST_PURR) said = root->worker_at;
                    diag_error_host(said, acts ? HW_WORKER_ACTS : HW_WORKER_ROLLS, STR_ARG(root->name));
                    diag_note_host(said, acts ? HW_WORKER_ACTS_NOTE : HW_WORKER_ROLLS_NOTE);
                }
                if (d != root) diag_note_at(d->at, "the worker calls '" STR_FMT "', which needs this access", STR_ARG(d->name));
                break;
            }
            for (int k = 0; k < c->calls.count; k++) {
                const call_site *site = &c->calls.items[k];
                if (site->from != d || site->to->is_extern) continue; // C remains trusted.
                bool known = false;
                for (int j = 0; j < seen.count; j++) known |= seen.items[j] == site->to;
                if (known) continue;
                vec_push(seen, site->to);
                vec_push(by, d == root ? site->call->at : by.items[at]);
            }
        }
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < c->prog->decls.count; i++) {
            decl *d = c->prog->decls.items[i];
            for (int k = 0; k < d->awaits.count; k++) {
                if (!d->uses_workers && d->awaits.items[k]->uses_workers) d->uses_workers = changed = true;
            }
        }
    }
}

// What an `[Embed] local worker` takes and returns, once the attributes have said which they are: another program
// gives its inputs as bytes and reads its result as bytes, so each is a value those bytes can say.
// A worker's own `T?`, as another program gives and reads it: what a `T?` field is kept as, the value and whether
// there is one. The struct is made here where no field has that T?, and ordered after what its value holds.
static void embed_worker_optional(const checker *c, const type t, const loc at)
{
    if (t.kind != TY_OPTIONAL) return;
    const type value = t.decl->fields.items[0].type;
    const type kept = optional_field_type(c, (type){value.kind, value.decl, t.of}, at);
    if (kept.kind == TY_STRUCT) order_struct(c->prog, kept.decl);
}

static void check_embed_workers(const checker *c)
{
    for (int i = 0; i < c->prog->decls.count; i++) {
        const decl *root = c->prog->decls.items[i];
        if (!root->is_worker || !root->embed_worker) continue;
        if (worker_embed_event(root->result)) {
            diag_error_rule(root->return_type_at, "an [Embed] worker can't return an event, which another program can't read as a value");
            diag_note("return a struct with its fields, or remove '[Embed]'");
        } else {
            embed_worker_optional(c, root->result, root->return_type_at);
        }
        for (int k = 0; k < root->params.count; k++) {
            const param *p = &root->params.items[k];
            if (p->given) continue; // Brought by a call, and refused there (given.inc)
            if (worker_embed_event(p->type)) {
                diag_error_rule(p->type_at, "an [Embed] worker can't take an event, which another program can't give as a value");
                diag_note("take a struct with its fields, or remove '[Embed]'");
            } else {
                embed_worker_optional(c, p->type, p->type_at);
            }
        }
    }
}
