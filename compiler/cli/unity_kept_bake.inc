// A project's bake, kept (part of unity_assets.c; unity_kept.inc). A save of one
// line of C# changes no prefab, so an editor's build takes the last bake as it is where everything it read is as it was:
// the assets, their metas and exports, the project's settings, the packages' unity.json and what its classes' facts say.
// The game's own lowered C# is no part of it, and is read each time.

// What reading the assets makes: the sources but the C#'s, and what else unity_sources has; and the scenes, which the
// C#'s loads are held to. What it warned of is kept with it (say_since), and said again by a build that takes it.
typedef struct bake {
    unity_sources out;
    int capacity;
    unity_scene *scenes;
    int scene_count, build_count;
    bool loads; // The C# loads scenes (csharp_loads_scenes)
} bake;

static void free_bake_scenes(bake *b)
{
    for (int i = 0; i < b->scene_count; i++) {
        free(b->scenes[i].path);
        free(b->scenes[i].name);
        free(b->scenes[i].base);
        free(b->scenes[i].ns);
        free(b->scenes[i].handler);
        free(b->scenes[i].scene);
        free(b->scenes[i].scene_name);
    }
    free(b->scenes);
    b->scenes = NULL;
    b->scene_count = 0;
}

// What a bake is besides what it reads: which purr made it, of which folder, for which build and with which packages
static text bake_key(const project *p, const unity_package *packages, const int count)
{
    text t = {0};
    putf(&t, "%s\n%s\n%d %d %d %d %d\n", kept_by, p->assets, dev_kept, listeners_write, listeners_held, listeners_strict, meshes.required);
    putf(&t, "%s\n", components_file ? components_file : UNITY_COMPONENTS_FILE);
    for (int i = 0; i < count; i++) putf(&t, "%s\t%s\n", packages[i].name, packages[i].folder);
    return t;
}

// The builds that share a folder each keep their own: an editor's, a batch run's
static const char *bake_name(void)
{
    static char name[32];
    snprintf(name, sizeof name, "bake%d%d%d%d%d.kept", dev_kept, listeners_write, listeners_held, listeners_strict, meshes.required);
    return name;
}

static void bake_put(text *t, const bake *b)
{
    char *warnings = say_since(bake_said);
    block(t, warnings);
    free(warnings);
    block_number(t, b->loads);
    block_number(t, b->build_count);
    block_number(t, b->scene_count);
    for (int i = 0; i < b->scene_count; i++) { // What scenes_named reads of one
        block_number(t, b->scenes[i].build);
        block(t, b->scenes[i].path);
        block(t, b->scenes[i].base);
    }
    block_number(t, b->out.count);
    for (int i = 0; i < b->out.count; i++) {
        block(t, b->out.items[i].path);
        block(t, b->out.items[i].package);
        block(t, b->out.items[i].text);
    }
    block(t, b->out.map);
    block(t, b->out.objects);
    block(t, b->out.meshes);
}

static bool bake_take(kept *k, bake *b, char **warnings);

// Takes the bake `name` where it was made with `key` and stands
static bool bake_taken(const char *name, const text *key, bake *b)
{
    kept k;
    char *warnings = NULL;
    const bool ok = kept_open(name, key, &k) && bake_take(&k, b, &warnings);
    if (ok && warnings) say_again(warnings);
    free(warnings);
    free(k.body);
    return ok;
}

// The bake another build of the project keeps (unity_assets_set_lender), for the C# of a game whose code didn't build:
// that build has just made it. Its kind is of no matter to what is baked, only to the C# written for listeners
static bool bake_lent(const project *p, const unity_package *packages, const int count, bake *b)
{
    if (!kept_lender || kept_checked()) return false;
    static const bool kinds[][3] = {{true, false, false}, {false, true, true}, {false, false, false}}; // An editor's, a batch run's
    char *folder = kept_folder;
    const bool was[3] = {listeners_write, listeners_held, listeners_strict};
    kept_folder = kept_lender;
    bool ok = false;
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0] && !ok; i++) {
        unity_assets_set_listeners(kinds[i][0], kinds[i][1], kinds[i][2]);
        text key = bake_key(p, packages, count);
        ok = bake_taken(bake_name(), &key, b);
        free(key.s);
    }
    unity_assets_set_listeners(was[0], was[1], was[2]);
    kept_folder = folder;
    return ok;
}

// Takes a bake from `k`. False where the file isn't as bake_put wrote it, and `b` is empty.
static bool bake_take(kept *k, bake *b, char **warnings)
{
    *b = (bake){0};
    *warnings = kept_text(k);
    b->loads = kept_number(k) != 0;
    b->build_count = (int)kept_number(k);
    const long long scenes = kept_number(k);
    int capacity = 0;
    for (long long i = 0; i < scenes && !k->bad; i++) {
        grow((void **)&b->scenes, &capacity, b->scene_count, sizeof *b->scenes);
        unity_scene *u = &b->scenes[b->scene_count++];
        memset(u, 0, sizeof *u);
        u->build = (int)kept_number(k);
        u->path = kept_text(k);
        u->base = kept_text(k);
        if (!u->path || !u->base) k->bad = true;
    }
    const long long count = kept_number(k);
    for (long long i = 0; i < count && !k->bad; i++) {
        grow((void **)&b->out.items, &b->capacity, b->out.count, sizeof *b->out.items);
        unity_source *s = &b->out.items[b->out.count++];
        s->path = kept_text(k);
        s->package = kept_text(k);
        s->text = kept_text(k);
        if (!s->path) k->bad = true;
    }
    b->out.map = kept_text(k);
    b->out.objects = kept_text(k);
    b->out.meshes = kept_text(k);
    if (!k->bad) return true;
    free_bake_scenes(b);
    unity_sources_free(&b->out);
    free(*warnings);
    *warnings = NULL;
    *b = (bake){0};
    return false;
}

// PURR_KEPT_CHECK: whether what was kept is what the project says now, and where they differ
static void bake_checked(const char *name, const char *before, const size_t before_size, const text *now)
{
    if (before_size == now->n && memcmp(before, now->s, now->n) == 0) return;
    kept_wrong(name);
    size_t at = 0;
    while (at < before_size && at < now->n && before[at] == now->s[at]) at++;
    const size_t from = at > 200 ? at - 200 : 0;
    const int was = (int)(before_size - from < 400 ? before_size - from : 400), is = (int)(now->n - from < 400 ? now->n - from : 400);
    say_note("it has, at byte %zu:\n%.*s", at, was, before + from);
    say_note("the project says:\n%.*s", is, now->s + from);
}
