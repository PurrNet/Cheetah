// The server's store in match code: Storage.Save(key, bytes), Storage.Load(key)
// or Storage.Load(key, entity), Storage.Delete(key), and Storage.List(prefix),
// with the key to go on after and the entity its answer goes to if any. They
// ask the machine that runs the match to keep, find, drop or list bytes under
// keys (purr/storage.h): nothing of the match changes when they're called, and
// what a load or a listing finds comes back as a Loaded or Listed event in a
// later tick, which are Purr's own declarations (storage_prelude). A match
// task can await a load or a listing instead: `await Storage.Load(key)` gives
// its bytes, and `await Storage.List(prefix[, after])` a StorageKeys, each
// failing with IOError, in the tick the answer is given to on every machine.
// Storage.Flush is local code's, a builtin like any other.
static decl *storage_loaded(const program *prog)
{
    return prelude_decl(prog, STORAGE_PRELUDE_PATH, "Loaded", DECL_EVENT);
}

static decl *storage_listed(const program *prog)
{
    return prelude_decl(prog, STORAGE_PRELUDE_PATH, "Listed", DECL_EVENT);
}

static decl *storage_keys(const program *prog)
{
    return prelude_decl(prog, STORAGE_PRELUDE_PATH, "StorageKeys", DECL_STRUCT);
}

// An awaited load or listing that names the entity its answer goes to, with the argument at `at`: the answer is the
// task's.
static void storage_names_entity(const loc at, const bool load)
{
    if (load) {
        diag_error_purr(at, "an awaited Storage.Load takes no entity: 'var bytes = await Storage.Load(key);'");
        diag_note("to send the entity a Loaded event instead, remove 'await': 'Storage.Load(key, entity);'");
    } else {
        diag_error_purr(at, "an awaited Storage.List takes no entity: 'var page = await Storage.List(prefix);' or 'await "
                   "Storage.List(prefix, after)'");
        diag_note("to send the entity a Listed event instead, remove 'await': 'Storage.List(prefix, entity);'");
    }
}

static bool storage_call(const checker *c, const expr *e)
{
    return visibility_owner(c, e->object, "Storage")
        && (str_eq_c(e->name, "Save") || str_eq_c(e->name, "Load") || str_eq_c(e->name, "Delete") || str_eq_c(e->name, "List"));
}

static type check_storage_static(checker *c, expr *e)
{
    program *prog = c->prog;
    const bool save = str_eq_c(e->name, "Save"), load = str_eq_c(e->name, "Load"), list = str_eq_c(e->name, "List");
    // `await Storage.Load(key)`, `await Storage.List(prefix[, after])`: the answer is the task's value
    const bool awaited = c->awaiting == e;
    refuse_arg_names(e, T_VOID_);
    if (e->type_arg.len) {
        diag_error_purr(e->type_arg_at, "Storage." STR_FMT " takes no type in '<>'", STR_ARG(e->name));
        return T_ERR;
    }
    if (awaited && !load && !list) {
        for (int i = 0; i < e->args.count; i++) {
            check_expr_want(c, e->args.items[i], i == 0 ? (type){TY_STRING, NULL} : list_of(prog, (type){TY_BYTE, NULL}));
        }
        diag_error_purr(e->at, "Storage." STR_FMT " can't be awaited. Write '%s'", STR_ARG(e->name),
                   save ? "Storage.Save(key, bytes);" : "Storage.Delete(key);");
        diag_note("it runs after the tick ends, and any later load sees the result");
        return T_ERR;
    }
    if (awaited && load && e->args.count == 2) {
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        storage_names_entity(e->args.items[1]->at, true);
        return T_ERR;
    }
    if (awaited && list && e->args.count == 3) {
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        storage_names_entity(e->args.items[2]->at, false);
        return T_ERR;
    }
    const int most = save || load ? 2 : list ? 3 : 1, least = save ? 2 : 1;
    if (awaited && (e->args.count < least || e->args.count > most)) {
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        diag_error_purr(e->at, load ? "an awaited Storage.Load takes a key: 'var bytes = await Storage.Load(key);'"
                               : "an awaited Storage.List takes a prefix, and optionally the key to start after: 'var "
                                 "page = await Storage.List(prefix);' or 'await Storage.List(prefix, after)'");
        return T_ERR;
    }
    if (e->args.count < least || e->args.count > most) {
        for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
        diag_error_purr(e->at, save ? "Storage.Save takes a key and its bytes: 'Storage.Save(key, bytes)'"
                        : load ? "Storage.Load takes a key, and optionally an entity for its Loaded event: "
                                 "'Storage.Load(key)' or 'Storage.Load(key, entity)'"
                        : list ? "Storage.List takes a prefix, and optionally the key to start after and an entity for "
                                 "its Listed event: 'Storage.List(prefix)' or 'Storage.List(prefix, after, entity)'"
                               : "Storage.Delete takes a key: 'Storage.Delete(key)'");
        return T_ERR;
    }
    const type key = {TY_STRING, NULL}, bytes = list_of(prog, (type){TY_BYTE, NULL}), entity = {TY_ENTITY, NULL};
    // A listing's second argument is the key it goes on after, or the entity its answer goes to: which, its type says
    bool after = list && e->args.count == 3;
    if (list && e->args.count == 2) {
        const type second = check_expr(c, e->args.items[1]);
        after = second.kind != TY_ENTITY;
        if (awaited && !after) {
            (void)check_expr(c, e->args.items[0]);
            storage_names_entity(e->args.items[1]->at, false);
            return T_ERR;
        }
    }
    e->arg_want.count = 0;
    bool typed = true;
    for (int i = 0; i < e->args.count; i++) {
        const type want = i == 0 ? key : save ? bytes : list && i == 1 && after ? key : entity;
        const type got = list && e->args.count == 2 && i == 1 ? check_expr_want_checked(c, e->args.items[i], want, true)
                                                               : check_expr_want(c, e->args.items[i], want);
        vec_push(e->arg_want, want);
        if (got.kind == TY_ERROR || same_type(got, want)) continue;
        const char *name = i == 0 ? (list ? "prefix" : "key") : save ? "bytes" : list && i == 1 && after ? "after" : "entity";
        diag_error_purr(e->args.items[i]->at, "Storage." STR_FMT " takes its %s as %s, not %s", STR_ARG(e->name), name,
                   type_name(want), type_name(got));
        if (list && e->args.count == 2 && i == 1 && !awaited) {
            diag_note("Storage.List's second argument is the key to start after, or the entity for its Listed event");
        }
        typed = false;
    }
    if (!typed) return T_ERR;
    if (c->in_input || (!c->system && !c->method)) {
        diag_error_rule(e->at, "only match code can use the server's store");
        return T_ERR;
    }
    if (inherits(c)) {
        note_act(c, false, e->at, "uses the server's store", false, true);
    } else if (in_async_function(c)) {
        if (c->method->task_side == TASK_LOCAL) { // What it did before made it this machine's
            diag_error_rule(e->at, "'" STR_FMT "' uses local state on line %d, so it's a local task and can't use "
                       "Storage." STR_FMT, STR_ARG(c->method->name), c->method->task_side_at.line, STR_ARG(e->name));
            diag_note("keep this machine's files with File and Directory, or use Storage in a match task");
            return T_ERR;
        }
        if (!note_task_side(c, TASK_MATCH, e->at)) return T_ERR;
    } else if (c->method || local_code(c)) {
        diag_error_rule(e->at, "only match code can use Storage." STR_FMT, STR_ARG(e->name));
        diag_note("keep this machine's files with File and Directory. To save match data, send a command and save in "
                  "its handler");
        return T_ERR;
    }
    decl *code = reading_code(c);
    if (code) code->calls_c = code->own_c = true; // What it asks keeps its order, as calls of C do
    // ...on one thread, in its rows' order, and after (or before) every other system that asks, as the world's one
    // list of requests is changed as a write to the match's own heap is: a system that writes that heap keeps its
    // rows in order, and two that do wait for each other
    note_text_write(c, true, e->at, NULL, true);
    if (!prog->uses_storage) prog->storage_at = e->at;
    prog->uses_storage = true;
    if (awaited) {
        // The task waits for its answer, which a later tick is given as input on every machine: the request and
        // the answer are its frame's (codegen.c, gen_stored_await), and no event is sent
        type value = bytes;
        if (list) {
            decl *keys = storage_keys(prog);
            if (!keys) {
                diag_error_purr(e->at, "write 'Storage.List' without a comment between its words");
                return T_ERR;
            }
            value = decl_type(keys);
        }
        const type result = result_of(prog, value, (type){TY_ENUM, prog->io_error}, false);
        if (load) prog->stored_load = result;
        else prog->stored_list = result;
        prog->uses_text = true;
        if (code) code->awaits_store |= load ? 1u : 2u;
        e->storage_await = true;
        e->c_callee = load ? "purr_storage_load" : "purr_storage_list";
        e->visibility_operation = VISIBILITY_WORLD | VISIBILITY_MUT | VISIBILITY_STORAGE;
        e->call = CALL_VISIBILITY;
        return result;
    }
    const bool targeted = e->args.count == (list ? (after ? 3 : 2) : 2);
    e->c_callee = save ? "purr_storage_save"
                : load ? (targeted ? "purr_storage_load_to" : "purr_storage_load")
                : list ? (after ? (targeted ? "purr_storage_list_after_to" : "purr_storage_list_after")
                                : (targeted ? "purr_storage_list_to" : "purr_storage_list"))
                       : "purr_storage_delete";
    e->visibility_operation = VISIBILITY_WORLD | VISIBILITY_MUT | VISIBILITY_STORAGE;
    e->call = CALL_VISIBILITY;
    if (load || list) {
        decl *answer = load ? storage_loaded(prog) : storage_listed(prog);
        if (!answer) {
            // Purr declares Loaded and Listed where a file's code has the words Storage, '.' and Load or List
            // (storage_prelude_wanted)
            diag_error_purr(e->at, "write 'Storage." STR_FMT "' without a comment between its words", STR_ARG(e->name));
            return T_ERR;
        }
        // The engine sends it: a handler of Loaded or Listed has a sender, and one that takes components needs the
        // entity every load or listing names
        e->type_decl = answer;
        vec_push(c->sends, e);
        vec_push(c->send_code, NULL); // (The engine's own event, whichever code asks: check_sends has nothing to say of it)
        if (!targeted && load && !prog->bare_load) {
            prog->bare_load = true;
            prog->bare_load_at = e->at;
        }
        if (!targeted && list && !prog->bare_list) {
            prog->bare_list = true;
            prog->bare_list_at = e->at;
        }
    }
    return T_VOID_;
}
