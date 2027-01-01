// Included by build.c. The installation is read-only at build time. An archive
// is an optimization for one target and one set of compiler inputs, independent
// of the project and of where the release was unpacked.
static void key_text(purr_sha256 *h, const char *text);
static void key_number(purr_sha256 *h, uint64_t n);
static bool engine_object_has_constructor(const char *path);

// An SDK from outside. setup sets the default one itself, and a build asks again after it.
static bool sdk_said(void)
{
#ifdef __APPLE__
    if (macos_sdk_found) return false;
#endif
    return getenv("SDKROOT") != NULL;
}

// -O3 is the level the libraries have anyway (debug_levels): Unity's Play Optimized asks for it.
static bool editor_defaults(const build_options *o)
{
    return !o->release && !o->distribution && (!o->optimization || !strcmp(o->optimization, debug_levels[C_ENGINE]))
           && !o->server && !o->linux_target
           && o->debug_implied && o->define_count == 1 && !getenv("CPATH") && !getenv("C_INCLUDE_PATH")
           && !getenv("CPLUS_INCLUDE_PATH") && !sdk_said() && !getenv("MACOSX_DEPLOYMENT_TARGET");
}

// What the libraries are compiled as: a Unity project's Play, with nothing of its own
static const char *const editor_symbols[] = {"DEBUG"};
static const build_options editor_build = {.folder = ".", .unity = true, .embed = true, .dev = true,
                                           .defines = editor_symbols, .define_count = 1, .debug_implied = true};

static char *editor_source(const build *b, const char *name)
{
    return !strcmp(name, "engine") ? path_join(b->root, "src/engine")
                                  : format("%s/src/packages/%s", b->root, name);
}

// The two objects with constructors always go on the command line, including
// when the game linker takes only referenced members of the engine archive.
static file_list editor_outputs(const char *dir, const char *name)
{
    file_list files = {0};
    if (!strcmp(name, "engine")) {
        add_file(&files, "memory.c.o");
        add_file(&files, "page.c.o");
    }
    char *lib = format("lib%s.a", name, NULL);
    add_file(&files, lib);
    free(lib);
    for (int i = 0; i < files.count; i++) {
        char *base = files.items[i];
        files.items[i] = path_join(dir, base);
        free(base);
    }
    return files;
}

// Paths, mtimes and the local compiler stamp are useful for a fast repeat
// check in one project. The shipping key instead covers relative names and
// contents, including the archive itself. Don't read the archives on warm edits.
static bool editor_key(const build *b, const char *name, const file_list *outputs, const char *expected,
                       char digest[65])
{
    const bool engine = !strcmp(name, "engine");
    char *folder = editor_source(b, name);
    file_list files = own_files_of(b->include, header_extensions);
    char *dir = path_join(folder, "");
    own_files sources = {source_extensions, files};
    folder_find_own(dir, "", add_own_file, &sources);
    sources.extensions = header_extensions;
    folder_find_own(dir, "", add_own_file, &sources);
    files = sources.list;
    free(dir);
    free(folder);
    if (files.count > 1) qsort(files.items, (size_t)files.count, sizeof(char *), path_order);
    const int inputs = files.count;
    for (int i = 0; i < outputs->count; i++) add_file(&files, outputs->items[i]);

    char *cache = format("%s/editor-%s.check", b->cache, name);
    char check[96] = "";
    bool ok = true, hit = false;
    if (expected) {
        char *flags = stamp_of(b, C_ENGINE, !engine);
        uint64_t local = hash_text(0xCBF29CE484222325ull, flags);
        free(flags);
        for (int i = 0; i < files.count; i++) local = hash_file(local, files.items[i]);
        snprintf(check, sizeof check, "%s %016llx", expected, (unsigned long long)local);
        char *old = sys_read_file(cache, NULL);
        hit = old && !strcmp(check, old);
        free(old);
    }
    if (!hit) {
        purr_sha256 h;
        purr_sha256_init(&h);
        key_text(&h, "purr editor archive 1");
        key_text(&h, PURR_VERSION);
        key_text(&h, name);
#ifdef PURR_EMBEDDED_CLANG
        key_text(&h, "clang " PURR_LLVM_VERSION);
#else
        // The compiler's own date and size, not when it was put here (sys_file_stamp has that too): Validate makes the
        // libraries in one container and uses them in others, each with the same package of clang newly installed
        key_text(&h, b->compiler);
        key_number(&h, sys_file_written(b->compiler));
        key_number(&h, (uint64_t)sys_file_size(b->compiler));
#endif
#ifdef __APPLE__
        key_text(&h, "macos " __VERSION__);
#if defined(__aarch64__) || defined(__arm64__)
        key_text(&h, "arm64");
#else
        key_text(&h, "x86_64");
#endif
#endif
        args flags = {0};
        config_flags(&flags, b, false, C_ENGINE);
        if (!engine) c_defines(&flags, b);
        arg_list(&flags, cpp_flags);
        for (int i = 0; i < flags.count; i++)
            key_text(&h, flags.items[i] == build_target.sysroot_flag ? "<sysroot>" : flags.items[i]);
        free(flags.items);
        for (int i = 0; i < files.count; i++) {
            size_t size;
            const char *file = files.items[i];
            char *bytes = sys_read_file(file, &size);
            if (!bytes) {
                ok = false;
                break;
            }
            key_text(&h, i < inputs ? file + strlen(b->root) : path_base(file));
            key_number(&h, size);
            purr_sha256_add(&h, bytes, size);
            free(bytes);
        }
        uint8_t sum[32];
        purr_sha256_end(&h, sum);
        for (int i = 0; i < 32; i++) snprintf(digest + 2 * i, 3, "%02x", sum[i]);
        if (expected) {
            ok = ok && !strcmp(expected, digest);
            if (ok) sys_write_text(cache, check);
        }
    }
    free(cache);
    free_files(&files);
    return ok;
}

static bool installed_library(const build *from, const char *name, file_list *objects)
{
    build as_library = *from; // Only read. What works wherever it's loaded (config_flags) goes in a program too
    as_library.library = true;
    const build *b = &as_library;
    char *dir = path_join(b->root, "lib/editor");
    char *key = format("%s/%s.sha256", dir, name);
    char *expected = sys_file_size(key) == 64 ? sys_read_file(key, NULL) : NULL;
    free(key);
    bool ok = false;
    if (expected && strlen(expected) == 64) {
        file_list files = editor_outputs(dir, name);
        char digest[65];
        ok = editor_key(b, name, &files, expected, digest);
        if (ok) {
            for (int i = 0; i < files.count; i++) add_file(objects, files.items[i]);
        }
        free_files(&files);
    }
    free(expected);
    free(dir);
    return ok;
}

// The engine for the program that runs a game's build code (codegen_options.build_engine_made), whatever that game is
// built for and as: the program is this machine's, and the engine gives the same at any level. `user` is the build.
static const char *const *engine_of_this_machine(void *user)
{
    build *b = user;
    if (!editor_defaults(&editor_build)) return NULL;
    build here = *b; // Only read, but for what says what it's for
    here.opts = &editor_build;
    here.universal = false;
    here.cache = format("%s/.purr/build-code", b->folder, NULL); // Where its program is made, for every build of the game
    const target game = build_target;
    build_target = (target){0};
    free_files(&b->build_engine);
    const bool found = find_target(b->root, &editor_build) && installed_library(&here, "engine", &b->build_engine);
    free(here.cache);
    free(build_target.sysroot_dir);
    free(build_target.sysroot_flag);
    free(build_target.builtins);
    build_target = game;
    const int count = b->build_engine.count;
    if (!found || count >= (int)(sizeof b->build_engine_files / sizeof b->build_engine_files[0])) return NULL;
    for (int i = 0; i < count; i++) b->build_engine_files[i] = b->build_engine.items[i];
    b->build_engine_files[count] = NULL;
    return b->build_engine_files;
}

// Preserve the source build's link order and its inclusion of every package
// and host object. The -Xlinker spelling also handles commas in install paths.
static void link_object_list(args *a, const file_list *files, bool direct, bool whole)
{
    for (int i = 0; i < files->count; i++) {
        const char *file = files->items[i];
        if (!whole || !has_extension(file, ".a")) {
            arg(a, file);
            continue;
        }
#ifdef __APPLE__
        (void)direct;
        arg(a, "-Xlinker");
        arg(a, "-force_load");
        arg(a, "-Xlinker");
        arg(a, file);
#else
        arg(a, direct ? "--whole-archive" : "-Wl,--whole-archive");
        arg(a, file);
        arg(a, direct ? "--no-whole-archive" : "-Wl,--no-whole-archive");
#endif
    }
}

// Packaging only. cmake/package.cmake gives the staged purr a fresh working
// directory and an archiver. Compile with the editor's actual job builders.
int purr_precompile_editor(const char *root, const char *ar)
{
    build b = {0};
    if (!editor_defaults(&editor_build) || sys_exists("editor") || sys_exists(".purr")) {
        say_error("package the editor libraries in a fresh directory with default compiler settings");
        return 1;
    }
    if (!setup(&b, root, &editor_build, true) || !sys_mkdirs("editor")) return 1;
    const char *names[] = {"engine", "box2d", "box3d"};
    const char *packages[] = {NULL, "Box2D", "Box3D"};
    file_list objects[3] = {0};
    compiles list = {0};
    queue_engine(&b, &list);
    objects[0] = b.engine;
    for (int i = 1; i < 3; i++) {
        char *folder = editor_source(&b, names[i]);
        queue_c_files(&b, &list, folder, packages[i], true, &objects[i], NULL);
        free(folder);
    }
    char *map = format("-ffile-prefix-map=%s=.", root, NULL);
    for (int i = 0; i < list.count; i++) {
        compile_job *job = &list.items[i];
        arg(&job->a, map);
        arg(&job->a, "-fdebug-compilation-dir=.");
#ifdef _WIN32
        // CodeView otherwise records the build machine's absolute command and
        // object paths. These jobs have no generated include directory.
        arg(&job->a, "-gno-codeview-command-line");
        job->made[3] = format("-object-file-name=%s", path_base(job->made[1]), NULL);
        arg(&job->a, "-Xclang");
        arg(&job->a, job->made[3]);
#endif
    }
    const bool compiled = run_compiles(&b, &list);
    free(map);
    if (!compiled) return 1;
    for (int i = 0; i < 3; i++) {
        file_list outputs = editor_outputs("editor", names[i]);
        const char *archive = outputs.items[outputs.count - 1];
        args a = {0};
        arg(&a, ar);
        arg(&a, "rcsD");
        arg(&a, archive);
        for (int j = 0; j < objects[i].count; j++) {
            const char *object = objects[i].items[j];
            if (i == 0 && engine_object_has_constructor(object)) {
                char *to = path_join("editor", path_base(object));
                if (!sys_copy_file(object, to)) return 1;
                free(to);
            } else arg(&a, object);
        }
        if (a.count == 3 || sys_run(a.items, NULL, false) != 0) return 1;
        free(a.items);
        char digest[65];
        char *key = format("editor/%s.sha256", names[i], NULL);
        if (!editor_key(&b, names[i], &outputs, NULL, digest) || !sys_write_text(key, digest)) return 1;
        free(key);
        free_files(&outputs);
        free_files(&objects[i]);
    }
    return 0;
}
