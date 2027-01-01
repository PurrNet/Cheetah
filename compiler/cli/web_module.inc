// purr web: the game for a page whose own program shows it. Included by build.c, after the
// page program (page_main) and build_page_program.
//
// Into the output folder:
//   game-<hash>.wasm, game-<hash>.pack  the page program and the game's pack, named by their bytes so a browser
//                                       keeps them until a build changes them
//   purr-<hash>.js                      purr.js, which runs the program in the page
//   game.js, game.d.ts                  the module the page imports: `game` (where those files are, and the build's
//                                       types hash) and each of the game's components, singletons, commands and
//                                       events, typed
//
// The module names its files with `new URL("./...", import.meta.url)`, which a bundler (Vite, webpack, Rollup) follows
// and a page served as it is reads beside the module.

// The game's own types the module declares (structs, enums, components), as they're written in it
typedef VEC(const char *) web_names; // From the compiler's arena, as VEC is

static bool web_names_has(const web_names *names, const char *name)
{
    for (int i = 0; i < names->count; i++) {
        if (strcmp(names->items[i], name) == 0) return true;
    }
    return false;
}

// The JavaScript a value of `shape` (the outline's, which says what purr_embed_shape does) is on the page, as values.ts
// reads it. Builders (sb) are the compiler arena's, never freed here
static void web_type(sb *out, const json *shape, const web_names *names)
{
    static const struct { const char *kind, *js; } plain[] = {
        {"bool", "boolean"}, {"byte", "number"}, {"char", "string"}, {"long", "bigint"}, {"quaternion", "Rotation"},
        {"color", "{ readonly r: number; readonly g: number; readonly b: number; readonly a: number }"},
        {"rect", "{ readonly x: number; readonly y: number; readonly width: number; readonly height: number }"},
        {"matrix", "readonly number[]"}, {"doubleMatrix", "readonly number[]"}, {"prefab", "number"}, {"text", "string"},
        {"entity", "Entity | null"}, {"localEntity", "Entity | null"}, {"player", "number"}, {"object", "bigint"},
    };
    const char *kind = json_str(json_get(shape, "kind"));
    if (!kind) kind = "other";
    for (size_t i = 0; i < sizeof plain / sizeof plain[0]; i++) {
        if (strcmp(plain[i].kind, kind) == 0) {
            sb_put(out, plain[i].js);
            return;
        }
    }
    const json *item = json_get(shape, "item");
    if (strcmp(kind, "int") == 0 || strcmp(kind, "float") == 0 || strcmp(kind, "double") == 0) {
        const int dim = json_int(json_get(shape, "dim"), 1);
        if (dim > 1) sb_printf(out, "Vector%d", dim);
        else sb_put(out, "number");
    } else if (strcmp(kind, "list") == 0 || strcmp(kind, "array") == 0) {
        sb_put(out, "readonly (");
        web_type(out, item, names);
        sb_put(out, ")[]");
    } else if (strcmp(kind, "map") == 0) {
        sb_put(out, "ReadonlyMap<");
        web_type(out, item, names);
        sb_put(out, ", ");
        web_type(out, json_get(shape, "value"), names);
        sb_put(out, ">");
    } else if (strcmp(kind, "set") == 0) {
        sb_put(out, "ReadonlySet<");
        web_type(out, item, names);
        sb_put(out, ">");
    } else if (strcmp(kind, "optional") == 0) {
        web_type(out, item, names);
        sb_put(out, " | null");
    } else {
        // One of the game's own, written as it's declared in the module; one the module doesn't have is there, untyped
        const char *name = json_str(json_get(shape, "name"));
        if (name && web_names_has(names, name)) sb_put(out, name);
        else sb_printf(out, "unknown /* %s */", name ? name : kind);
    }
}

// Whether the page isn't given a value: a grid's, a C library's, and what holds one of those
static bool web_unshown(const json *shape)
{
    const char *kind = json_str(json_get(shape, "kind"));
    if (!kind || strcmp(kind, "grid") == 0 || strcmp(kind, "other") == 0) return true;
    const json *item = json_get(shape, "item"), *value = json_get(shape, "value");
    return (item && web_unshown(item)) || (value && web_unshown(value));
}

// A doc comment of the outline's text, at `indent`
static void web_doc(sb *out, const char *doc, const char *indent)
{
    if (!doc || !*doc) return;
    sb_printf(out, "%s/**", indent);
    bool lines = strchr(doc, '\n') != NULL;
    if (lines) sb_printf(out, "\n%s *", indent);
    sb_put(out, " ");
    for (const char *c = doc; *c; c++) {
        if (*c == '\n') sb_printf(out, "\n%s * ", indent);
        else if (*c == '*' && c[1] == '/') sb_put(out, "*\\/");
        else sb_putn(out, c, 1);
    }
    sb_printf(out, lines ? "\n%s */\n" : " */\n", indent);
}

// The declarations of the module, grouped by the namespace they're in ("Box3D.Body" is Body in Box3D)
typedef struct web_decl {
    const json *d;
    const char *kind, *name; // name: qualified, as the outline says it
} web_decl;

static bool web_identifier(const char *name, const size_t len)
{
    if (!len || !(isalpha((unsigned char)name[0]) || name[0] == '_')) return false;
    for (size_t i = 1; i < len; i++) {
        if (!isalnum((unsigned char)name[i]) && name[i] != '_') return false;
    }
    static const char *const reserved[] = {"break", "case", "catch", "class", "const", "continue", "debugger", "default",
                                           "delete", "do", "else", "enum", "export", "extends", "false", "finally", "for",
                                           "function", "if", "import", "in", "instanceof", "new", "null", "return",
                                           "super", "switch", "this", "throw", "true", "try", "typeof", "var", "void",
                                           "while", "with", "yield", "let", "static", "implements", "interface",
                                           "package", "private", "protected", "public", "await"};
    for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; i++) {
        if (strlen(reserved[i]) == len && strncmp(reserved[i], name, len) == 0) return false;
    }
    return true;
}

// The namespace part of a qualified name ("Box3D" of "Box3D.Body"), its length; 0 for a name in none
static size_t web_space_len(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot ? (size_t)(dot - name) : 0;
}

static const char *web_last(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot ? dot + 1 : name;
}

// A component's, a singleton's, a command's or an event's object in game.js: what the packages know it by. A command says
// whether it's for an entity (its code takes components), so sending one is checked for its target before it goes.
static void web_value(sb *js, const web_decl *w)
{
    sb_printf(js, "Object.freeze({ kind: \"%s\", name: ", w->kind);
    put_json_text(js, w->name);
    if (strcmp(w->kind, "command") == 0) {
        sb_printf(js, ", perEntity: %s", json_get(w->d, "perEntity") ? "true" : "false");
        // Its text values' defaults, which the schema's default bytes don't hold
        const json *fields = json_get(w->d, "fields");
        bool any = false;
        for (int i = 0; fields && i < fields->count; i++) {
            const char *text = json_str(json_get(fields->items[i], "text"));
            const char *name = json_str(json_get(fields->items[i], "name"));
            if (!text || !name) continue;
            sb_put(js, any ? ", " : ", texts: Object.freeze({ ");
            put_json_text(js, name);
            sb_put(js, ": ");
            put_json_text(js, text);
            any = true;
        }
        if (any) sb_put(js, " })");
    }
    sb_put(js, ", game })");
}

// One declaration's JavaScript (into `js`) and types (into `dts`), at `indent`
static void web_declare(sb *js, sb *dts, const web_decl *w, const web_names *names, const char *indent)
{
    const char *last = web_last(w->name);
    const bool command = strcmp(w->kind, "command") == 0;
    const char *of = command ? "Command" : strcmp(w->kind, "component") == 0 ? "Component" // What the module has it as
        : strcmp(w->kind, "singleton") == 0 ? "Singleton" : strcmp(w->kind, "event") == 0 ? "GameEvent" : NULL;
    const char *doc = json_str(json_get(w->d, "doc"));
    if (strcmp(w->kind, "enum") == 0) {
        const json *members = json_get(w->d, "members");
        web_doc(dts, doc, indent);
        if (json_get(w->d, "flags")) { // Any of its members together: their bits, as a number
            sb_printf(dts, "%sexport type %s = number;\n", indent, last);
            return;
        }
        sb_printf(dts, "%sexport type %s =", indent, last);
        for (int i = 0; members && i < members->count; i++) {
            sb_put(dts, i ? " | " : " ");
            put_json_text(dts, json_str(members->items[i]));
        }
        sb_put(dts, members && members->count ? ";\n" : " never;\n");
        return;
    }
    web_doc(dts, doc, indent);
    sb_printf(dts, "%sexport interface %s {\n", indent, last);
    const json *fields = json_get(w->d, "fields");
    char deeper[64];
    snprintf(deeper, sizeof deeper, "%s    ", indent);
    for (int i = 0; fields && i < fields->count; i++) {
        const json *f = fields->items[i];
        const char *field = json_str(json_get(f, "name"));
        const char *type = json_str(json_get(f, "type"));
        const json *shape = json_get(f, "shape");
        if (!field || !type || !shape) continue;
        const char *field_doc = json_str(json_get(f, "doc"));
        // A command's values are on its own line, so the outline gives them its doc: said once, of the command
        if (command && field_doc && doc && strcmp(field_doc, doc) == 0) field_doc = NULL;
        const bool local = json_get(f, "local") != NULL;
        if (web_unshown(shape)) { // Said, not typed: reading it is an error that says the same (PWB0076)
            sb_printf(dts, "%s// %s (%s): the page isn't given it. Keep what it shows of it in a list or a map beside it\n", deeper, field, type);
            continue;
        }
        if (field_doc || local) {
            sb fdoc = {0};
            if (field_doc) sb_put(&fdoc, field_doc);
            if (local) sb_put(&fdoc, field_doc ? "\nLocal to this machine: never sent, rolled back or hashed." : "Local to this machine: never sent, rolled back or hashed.");
            web_doc(dts, fdoc.data, deeper);
        }
        sb_printf(dts, "%sreadonly ", deeper);
        if (web_identifier(field, strlen(field))) sb_put(dts, field);
        else put_json_text(dts, field);
        // A command's value with a default of its own may be left out of a send, as of a call in the game's code
        sb_put(dts, command && json_get(f, "default") ? "?: " : ": ");
        web_type(dts, shape, names);
        sb_put(dts, ";\n");
    }
    sb_printf(dts, "%s}\n", indent);
    if (!of) return;
    web_doc(dts, doc, indent);
    sb_printf(dts, "%sexport const %s: %s<%s>;\n", indent, last, of, last);
    sb_printf(js, "%s%s: ", indent, last);
    web_value(js, w);
    sb_put(js, ",\n");
}

// The module's two files from the build's outline. False after saying what's wrong.
static bool write_web_module(const char *dir, const build *b, const char *types_hash, const char *program_name,
                             const size_t program_size, const char *pack_name, const size_t pack_size,
                             const char *runtime_name)
{
    const char *outline = b->outline ? b->outline : "{\"declarations\": []}";
    const json *root = json_parse(outline, strlen(outline));
    const json *decls = root ? json_get(root, "declarations") : NULL;
    if (!decls || decls->kind != JSON_ARRAY) {
        json_release();
        say_error("couldn't read the game's outline, so game.js wasn't written; this is a bug in purr, "
                  "report it with the game's files");
        return false;
    }
    // What goes in the module, and the names its types are written by
    VEC(web_decl) kept = {0}; // The arena's, which the next build resets
    web_names names = {0};
    for (int i = 0; i < decls->count; i++) {
        const json *d = decls->items[i];
        const char *kind = json_str(json_get(d, "kind"));
        const char *name = json_str(json_get(d, "name"));
        if (!kind || !name) continue;
        if (strcmp(kind, "component") && strcmp(kind, "singleton") && strcmp(kind, "struct") && strcmp(kind, "enum")
            && strcmp(kind, "command") && strcmp(kind, "event")) continue;
        if (json_get(d, "local") && strcmp(kind, "singleton") == 0) continue; // This machine's alone: not in the match
        if (strncmp(web_last(name), "PurrShown_", 10) == 0) continue; // A View's of a class (model.ts), which the build binds
        // Every part of its name must be a JavaScript name
        bool usable = true;
        for (const char *part = name; usable && *part;) {
            const char *dot = strchr(part, '.');
            const size_t n = dot ? (size_t)(dot - part) : strlen(part);
            usable = web_identifier(part, n) && !(part == name && !dot && strcmp(name, "game") == 0);
            part = dot ? dot + 1 : part + n;
        }
        if (!usable) {
            say_warning("%s %s can't be exported from game.js because its name is reserved; rename it to "
                        "read it from the page", kind, name);
            continue;
        }
        vec_push(kept, ((web_decl){d, kind, name}));
        vec_push(names, name);
    }

    sb js = {0}, dts = {0};
    sb_put(&js, "// Generated by purr web. Do not edit: run `purr web` again after the game's files change.\n"
                "// The game, for @purrnet/cheetah's Simulation.load, and its components, singletons, commands and events.\n\n");
    sb_put(&js, "export const game = Object.freeze({\n    name: ");
    put_json_text(&js, b->name);
    sb_printf(&js, ",\n    typesHash: \"%s\",\n", types_hash);
    // What a Consensus room's project knows a build by: @purrnet/vite registers it
    sb_printf(&js, "    simulation: \"%s\",\n    players: %u,\n", b->info.simulation, (unsigned)b->info.max_players);
    if (b->info.pixels > 0) sb_printf(&js, "    pixels: %.9g,\n", (double)b->info.pixels); // Its y goes down: what a 2D renderer shows it by
    sb_printf(&js, "    runtime: new URL(\"./%s\", import.meta.url).href,\n", runtime_name);
    sb_printf(&js, "    program: Object.freeze({ url: new URL(\"./%s\", import.meta.url).href, size: %zu }),\n", program_name,
              program_size);
    if (pack_name) {
        sb_printf(&js, "    pack: Object.freeze({ url: new URL(\"./%s\", import.meta.url).href, size: %zu }),\n", pack_name,
                  pack_size);
    } else {
        sb_put(&js, "    pack: null,\n");
    }
    // The flags enums, whose values the page reads as numbers (their members' bits) where another enum's are names
    sb_put(&js, "    flags: Object.freeze([");
    for (int i = 0, n = 0; i < kept.count; i++) {
        if (strcmp(kept.items[i].kind, "enum") || !json_get(kept.items[i].d, "flags")) continue;
        if (n++) sb_put(&js, ", ");
        put_json_text(&js, kept.items[i].name);
    }
    sb_put(&js, "]),\n});\n");

    sb_put(&dts, "// Generated by purr web. Do not edit: run `purr web` again after the game's files change.\n"
                 "import type { Command, Component, Entity, Game, GameEvent, Rotation, Singleton, Vector2, Vector3, Vector4 } from \"@purrnet/cheetah\";\n\n"
                 "/** The game, for Simulation.load. */\nexport declare const game: Game;\n");

    // The declarations in no namespace, then each namespace's, which a namespace's object holds in game.js
    for (int i = 0; i < kept.count; i++) {
        if (web_space_len(kept.items[i].name)) continue;
        sb one = {0};
        sb_put(&dts, "\n");
        web_declare(&one, &dts, &kept.items[i], &names, "");
        if (one.len) { // `Name: Object.freeze(...)` as an export of its own
            sb_printf(&js, "export const %s = ", web_last(kept.items[i].name));
            web_value(&js, &kept.items[i]);
            sb_put(&js, ";\n");
        }
    }
    for (int i = 0; i < kept.count; i++) {
        const size_t n = web_space_len(kept.items[i].name);
        if (!n) continue;
        bool first = true; // The first of its namespace, which writes the namespace's whole
        for (int j = 0; j < i && first; j++) {
            first = !(web_space_len(kept.items[j].name) == n && strncmp(kept.items[j].name, kept.items[i].name, n) == 0);
        }
        if (!first) continue;
        // A namespace of namespaces (A.B.C) is written as one name A_B in the module's objects: rare, and readable
        char space[256];
        snprintf(space, sizeof space, "%.*s", (int)n, kept.items[i].name);
        for (char *c = space; *c; c++) {
            if (*c == '.') *c = '_';
        }
        sb_printf(&dts, "\nexport declare namespace %s {\n", space);
        sb_printf(&js, "export const %s = Object.freeze({\n", space);
        for (int j = i; j < kept.count; j++) {
            if (web_space_len(kept.items[j].name) != n || strncmp(kept.items[j].name, kept.items[i].name, n) != 0) continue;
            web_declare(&js, &dts, &kept.items[j], &names, "    ");
        }
        sb_put(&dts, "}\n");
        sb_put(&js, "});\n");
    }
    json_release();

    char *js_path = path_join(dir, "game.js");
    char *dts_path = path_join(dir, "game.d.ts");
    const char *failed = !write_atomic_if_changed(js_path, js.data, js.len) ? js_path
                         : !write_atomic_if_changed(dts_path, dts.data, dts.len) ? dts_path : NULL;
    const bool ok = !failed;
    if (failed) say_cant_write(failed);
    free(js_path);
    free(dts_path);
    return ok;
}

// A file of the output named by its bytes: <stem>-<16 hex digits of their SHA-256>.<extension>, into `name`
static bool web_file(const char *dir, const char *stem, const char *extension, const char *data, const size_t size,
                     char *name, const size_t name_size)
{
    uint8_t hash[32];
    purr_sha256_of(data, size, hash);
    snprintf(name, name_size, "%s-%02x%02x%02x%02x%02x%02x%02x%02x.%s", stem, hash[0], hash[1], hash[2], hash[3], hash[4],
             hash[5], hash[6], hash[7], extension);
    char *path = path_join(dir, name);
    const bool ok = write_atomic_if_changed(path, data, size);
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

// The files an earlier build left that this one's don't name: game-<hash>.wasm and .pack, purr-<hash>.js
typedef struct web_kept {
    const char *dir;
    const char *const *names;
} web_kept;

static void web_remove_old(void *user, const char *name, const bool is_dir)
{
    const web_kept *k = user;
    if (is_dir) return;
    const size_t n = strlen(name);
    const bool ours = (strncmp(name, "game-", 5) == 0 && ((n > 5 && strcmp(name + n - 5, ".wasm") == 0) || (n > 5 && strcmp(name + n - 5, ".pack") == 0)))
                      || (strncmp(name, "purr-", 5) == 0 && n > 3 && strcmp(name + n - 3, ".js") == 0);
    if (!ours) return;
    for (int i = 0; k->names[i]; i++) {
        if (strcmp(k->names[i], name) == 0) return;
    }
    char *path = path_join(k->dir, name);
    sys_remove(path);
    free(path);
}

static void keep_schedule(const char *dir, const char *gen, const char *marked);

int purr_web(const char *root, const build_options *opts)
{
    build b = {0};
    if (!build_setup(&b, root, opts, false)) return 1;
    char *dir = path_absolute(opts->output);
    char *gen = path_join(b.cache, "gen-page");
    if (!sys_mkdirs(dir) || !sys_mkdirs(gen)) {
        say_error("can't make %s", sys_exists(dir) ? gen : dir);
        free(gen);
        free(dir);
        return 1;
    }
    int code = 1;
    b.schedule_wanted = !opts->release && !opts->distribution; // A dev server's: its page of the schedule, and its hints
    char *program = path_join(b.cache, "page.wasm");
    char *pack = NULL, *wasm = NULL, *packed = NULL, *runtime = NULL;
    size_t wasm_len = 0, pack_len = 0;
    b.of = built_of_begin(&b, dir);
    if (!build_page_program(&b, gen, program, "page", !opts->release && !opts->distribution)) goto done;
    wasm = sys_read_file(program, &wasm_len);
    pack = pack_of(gen);
    packed = pack && sys_exists(pack) ? sys_read_file(pack, &pack_len) : NULL;
    char *runtime_path = path_join(root, opts->distribution ? "web/purr.release.js" : "web/purr.js");
    runtime = sys_read_file(runtime_path, NULL);
    free(runtime_path);
    if (!wasm || !runtime) {
        say_error("the web page's files are missing from %s/web; reinstall purr", root);
        goto done;
    }
    strip_reloading(runtime);
    if (packed && pack_ships_compressed(opts)) { // As purr build --web's page downloads it (purr/pack.h)
        size_t compressed_len = 0;
        char *compressed = (char *)purr_pack_compress((const uint8_t *)packed, pack_len, pack_each, &compressed_len);
        free(packed);
        packed = compressed;
        pack_len = compressed_len;
    }
    char types_hash[17];
    if (!game_types_in(gen, types_hash)) {
        say_error("the game's generated C has no types hash, so game.js wasn't written; this is a bug in purr, "
                  "report it with the game's files");
        goto done;
    }
    char program_name[64], pack_name[64] = "", runtime_name[64];
    if (!web_file(dir, "game", "wasm", wasm, wasm_len, program_name, sizeof program_name)
        || (packed && !web_file(dir, "game", "pack", packed, pack_len, pack_name, sizeof pack_name))
        || !web_file(dir, "purr", "js", runtime, strlen(runtime), runtime_name, sizeof runtime_name)) goto done;
    if (!write_web_module(dir, &b, types_hash, program_name, wasm_len, packed ? pack_name : NULL, pack_len, runtime_name)) goto done;
    const char *const named[] = {program_name, pack_name, runtime_name, NULL};
    web_kept k = {dir, named};
    sys_list(dir, web_remove_old, &k);
    keep_schedule(dir, gen, b.schedule);
    if (b.of) built_of_end(b.of, types_hash, pack_name, "", "", NULL, NULL);
    say_done("built the game for a web page in %s (import it from game.js)", dir);
    static const char *const kinds[] = {"game", "pack", "runtime"};
    for (int i = 0; i < 3; i++) {
        char *made = path_join(dir, named[i]);
        if (named[i][0]) say_made(kinds[i], made);
        free(made);
    }
    char *module = path_join(dir, "game.js");
    say_made("module", module);
    free(module);
    code = 0;
done:
    built_of_free(b.of);
    free(runtime);
    free(packed);
    free(pack);
    free(wasm);
    free(program);
    free(gen);
    free(dir);
    return code;
}
