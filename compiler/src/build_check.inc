// Build code: functions that run while the game builds, and the assets and constants
// they make. An asset's or a constant's value, when build code makes it, is a function of its own, made here and then
// checked and generated as any other: `T PurrBuild_<name>() { return <value>; }`, T what it returns (build_result).
// What it returns is what the game is built with (build_code.c runs it).

// The function that makes `owner`'s value, returning `value`. It's in the owner's namespace, and named so no code
// can name it.
static decl *value_function(checker *c, decl *owner, const char *prefix, type_ref *result, expr *value)
{
    decl *fn = NEW(decl);
    fn->kind = DECL_FUNCTION;
    fn->unit = owner->unit;
    fn->at = owner->at;
    fn->end = owner->end;
    sb name = {0};
    sb_printf(&name, "%s_" STR_FMT, prefix, STR_ARG(owner->name));
    fn->name = str_from(name.data);
    const str ns = decl_ns(owner);
    if (ns.len) {
        sb qualified = {0};
        sb_printf(&qualified, STR_FMT "." STR_FMT, STR_ARG(ns), STR_ARG(fn->name));
        fn->qualified = str_from(qualified.data);
    } else fn->qualified = fn->name;
    sb cname = {0};
    c_name_of(fn, &cname);
    fn->c_name = cname.data;
    fn->return_type_ref = result;
    fn->return_type_name = result->text;
    fn->return_type_at = fn->return_type_qual_at = owner->at;
    fn->is_build = true;
    fn->build_at = owner->at;
    fn->build_owner = owner;
    stmt *ret = NEW(stmt);
    ret->kind = S_RETURN;
    ret->at = value->at;
    ret->value = value;
    stmt *body = NEW(stmt);
    body->kind = S_BLOCK;
    body->at = value->at;
    body->end = owner->end;
    vec_push(body->stmts, ret);
    fn->body = body;
    fn->body_at = value->at;
    vec_push(c->prog->decls, fn);
    return fn;
}

static void build_function(checker *c, decl *owner, type_ref *result, expr *value)
{
    owner->build_fn = value_function(c, owner, "PurrBuild", result, value);
    vec_push(c->prog->build_roots, owner);
}

// A constant worked out by code: one whose value isn't a constant expression, like a call to a function
// (`const List<float> CURVE = Bake(64);`). Its value is the build's, so only what reads values as the game runs can
// read it, as for an asset.
// Whether `e` calls something: what makes a constant's value build code, rather than a mistake.
static bool build_calls(const expr *e)
{
    if (!e) return false;
    if (e->kind == E_CALL || e->kind == E_METHOD) return true;
    if (build_calls(e->object) || build_calls(e->lhs) || build_calls(e->rhs) || build_calls(e->cond)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (build_calls(e->args.items[i])) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (build_calls(e->inits.items[i].value)) return true;
    }
    return false;
}

static bool build_constant(const checker *c, const decl *k)
{
    static int depth;
    if (k->build_fn) return true;
    if (!k->value || depth > 64 || !build_calls(k->value)) return false;
    checker scoped = *c;
    scoped.unit = k->unit;
    scoped.assets_constant = false;
    depth++;
    const bool built = !is_constant(&scoped, k->value);
    depth--;
    return built;
}

// const T NAME = <not a constant>;: the function that returns its value.
static void build_constant_function(checker *c, decl *k)
{
    type_ref *r = (type_ref *)type_ref_or_text(k->return_type_ref, k->return_type_name);
    build_function(c, k, r, k->value);
}

// What a built constant can be: what any constant can, arrays of plain values (constant_type says), and lists of
// plain values (`List<float>`), which the pack holds. Not maps, sets or grids, nor a list of lists or text.
static bool build_constant_type_ok(const type t, const loc at)
{
    if (t.kind == TY_LIST) {
        const type element = t.decl->fields.items[0].type;
        if (holds_heap(element) || holds_render_resource(element) || holds_callable(element)
            || element.kind == TY_ENTITY || element.kind == TY_LOCAL_ENTITY || element.kind == TY_MESH) {
            diag_error_purr(at, "a constant list can only hold plain values (numbers, vectors, colors, enums and structs of "
                       "them), not %s", type_name(element));
            return false;
        }
        return true;
    }
    return true;
}

// What an asset's build code returns: what it is. NULL for one that code can't make yet, which `why` says.
static type_ref *build_result(const decl *k, const char **why)
{
    *why = NULL;
    if (k->asset_many) {
        *why = "build code can't make a list or a map of files yet. Declare each file separately";
        return NULL;
    }
    switch (k->asset_kind) {
    case ASSET_TEXT: case ASSET_BYTES: case ASSET_GRID: case ASSET_MESH:
        return (type_ref *)type_ref_or_text(k->return_type_ref, k->return_type_name);
    case ASSET_SKINNED: *why = "build code can't make a SkinnedMesh yet, only text, bytes, images and meshes"; return NULL;
    default: *why = "build code can't make an animation yet, only text, bytes, images and meshes"; return NULL;
    }
}

// The built-in struct build code uses, MeshLevel: a declaration of the program's, with its fields' types,
// once a game's code names it. Only then, so no other game's declarations, lists or names are numbered differently.
static void build_struct_ready(checker *c, decl *d)
{
    if (d->named) return;
    d->qualified = d->name;
    sb cname = {0};
    c_name_of(d, &cname);
    d->c_name = cname.data;
    vec_push(c->prog->decls, d);
    checker scoped = *c;
    scoped.unit = d->unit;
    resolve_field_types(&scoped, d);
    d->named = true;
    if (c->fields_ordered) order_struct(c->prog, d); // Named after the structs were put in order
}

// asset T name = <build code>;: the function that makes it.
static void build_asset_function(checker *c, decl *k)
{
    const char *why;
    type_ref *result = build_result(k, &why);
    if (!result) {
        diag_error_rule(k->value->at, "%s", why);
        return;
    }
    build_function(c, k, result, k->value);
}

// Why `d` can't run while the game builds, or NULL: what it does that needs a running game.
static const char *build_effect(const decl *d)
{
    if (d->view_context || d->frame_time) return "read the frame";
    if (d->uses_io) return "access files or the network. Declare an asset to read a file";
    if (d->world_local || d->world_match || d->uses_this || d->world_uses.count)
        return "read or change a world";
    if (d->acts[0] || d->acts[1]) return "send events, or spawn or change entities";
    if (d->starts_tasks || d->is_async || d->uses_workers) return "start or wait for tasks";
    if (d->rolls || d->reads_seed) return "roll the match's random numbers. Use Math.Hash, or a Random with its own "
                                          "seed";
    for (int i = 0; i < DEVICE_WORDS; i++) {
        if (d->device_uses[i]) return "read devices";
    }
    if (d->takes_action || d->borrows_queries) return "borrow queries or run actions";
    if (d->is_extern) return "call C yet";
    return NULL;
}

static bool build_known(const decl *const *seen, const int count, const decl *d)
{
    for (int i = 0; i < count; i++) {
        if (seen[i] == d) return true;
    }
    return false;
}

// Every build function, and all it calls, can run while the game builds; and only build code calls a `build`
// function, which runs nowhere else.
static void check_build_code(const checker *c)
{
    for (int k = 0; k < c->calls.count; k++) {
        const call_site *site = &c->calls.items[k];
        if (!site->to->is_build || site->to->build_owner || (site->from && site->from->is_build)) continue;
        const loc at = site->call ? site->call->at : site->to->at;
        diag_error_rule(at, "'" STR_FMT "' is a build function, so only build code can call it", STR_ARG(site->to->name));
        diag_note("call it from an asset's or a constant's value, or from another build function, like 'const "
                  STR_FMT " VALUE = " STR_FMT "(...);'", STR_ARG(site->to->return_type_name), STR_ARG(site->to->name));
    }
    for (int i = 0; i < c->prog->decls.count; i++) {
        const decl *root = c->prog->decls.items[i];
        if (!root->is_build || root->kind != DECL_FUNCTION || (root->build_owner && root->build_owner->match_fn == root)) continue;
        VEC(const decl *) seen = {0};
        vec_push(seen, root);
        for (int at = 0; at < seen.count; at++) {
            const decl *d = seen.items[at];
            const char *effect = build_effect(d);
            if (effect) {
                const decl *owner = root->build_owner;
                if (owner) diag_error_rule(owner->at, "%s '" STR_FMT "' is made by build code, which can't %s",
                                      owner->kind == DECL_ASSET ? "asset" : "constant", STR_ARG(owner->name), effect);
                else diag_error_rule(root->build_at, "build function '" STR_FMT "' can't %s", STR_ARG(root->name), effect);
                if (d != root) diag_note_at(d->at, "it calls '" STR_FMT "', which does", STR_ARG(d->name));
                break;
            }
            for (int k = 0; k < c->calls.count; k++) {
                const call_site *site = &c->calls.items[k];
                if (site->from == d && !build_known(seen.items, seen.count, site->to)) vec_push(seen, site->to);
            }
        }
    }
}
