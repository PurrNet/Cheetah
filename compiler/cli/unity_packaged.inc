// The assets of the project's packages (part of unity_assets.c). What the project has in Assets can have an instance of a
// prefab that came with a package, be a variant of one, or have one in a field, and use a package's physics material,
// mesh or clip. Each is looked for by its GUID, where the project's own assets of its kind haven't got it.
//
// Nothing else of a package is read: it can have hundreds of prefabs the game never names, and its scenes and its data
// aren't the game's. A prefab of one is part of what has the instance of it, and is baked as an asset of its own only
// where a field holds it (packaged_field).

#define KEPT_PACKAGED "packaged.kept"

typedef struct packaged_file {
    char guid[33];
    char *path;  // Absolute
    char *local; // As Unity has it: Packages/<package>/...
} packaged_file;

// The packages' files of the kinds a bake looks for, by their GUIDs
typedef struct packaged_files {
    packaged_file *items;
    int count, capacity;
    const disk_package *of; // While they're found: whose they are
} packaged_files;

struct packaged {
    packaged_files files;
    asset **assets; // Those the bake came to, each at an address of its own
    int count, capacity;
    asset **held; // ...and the prefabs of them that a field holds
    int held_count, held_capacity;
};

static void packaged_add(packaged_files *f, const char *guid, char *path, char *local)
{
    grow((void **)&f->items, &f->capacity, f->count, sizeof *f->items);
    packaged_file *x = &f->items[f->count++];
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    x->path = path;
    x->local = local;
}

static void packaged_clear(packaged_files *f)
{
    for (int i = 0; i < f->count; i++) {
        free(f->items[i].path);
        free(f->items[i].local);
    }
    free(f->items);
    *f = (packaged_files){0};
}

static void packaged_found(void *user, const char *meta)
{
    static const project any = {0};
    packaged_files *f = user;
    char *path = dup(meta), guid[33];
    path[strlen(path) - 5] = '\0';
    if (ends_with(path, ".unity") || meta_kind_of(&any, path) == META_OTHER || !read_meta_guid(meta, guid) || strlen(guid) != 32) {
        free(path);
        return;
    }
    text local = {0};
    putf(&local, "Packages/%s%s", f->of->name, path + strlen(f->of->folder));
    packaged_add(f, guid, path, local.s);
}

static void packaged_found_own(void *user, const char *meta, const int ext, const uint64_t stamp)
{
    (void)ext;
    (void)stamp;
    packaged_found(user, meta);
}

static int compare_packaged(const void *a, const void *b)
{
    const packaged_file *x = a, *y = b;
    const int c = strcmp(x->guid, y->guid);
    return c ? c : strcmp(x->local, y->local);
}

static void packaged_put(text *t, const packaged_files *f)
{
    block_number(t, f->count);
    for (int i = 0; i < f->count; i++) {
        block(t, f->items[i].guid);
        block(t, f->items[i].path);
        block(t, f->items[i].local);
    }
}

static bool packaged_take(kept *k, packaged_files *f)
{
    const long long count = kept_number(k);
    for (long long i = 0; i < count && !k->bad; i++) {
        char *guid = kept_text(k), *path = kept_text(k), *local = kept_text(k);
        if (!guid || !path || !local) k->bad = true;
        packaged_add(f, guid ? guid : "", path, local);
        free(guid);
    }
    if (k->bad) packaged_clear(f);
    return !k->bad;
}

// Those of the packages Unity fetched, which never change: found once for each set of packages, and kept
static void packaged_fetched(packaged_files *f, const disk_package *packages, const int count)
{
    text key = {0};
    int fetched = 0;
    putf(&key, "%s\n", kept_by);
    for (int i = 0; i < count; i++) {
        if (packages[i].fetched) putf(&key, "%s\t%s\n", packages[i].name, packages[i].folder), fetched++;
    }
    kept k = {0};
    const bool known = fetched && kept_open(KEPT_PACKAGED, &key, &k) && packaged_take(&k, f);
    free(k.body);
    if (fetched && (!known || kept_checked())) {
        text was = {0}, made = {0};
        packaged_put(&was, f);
        packaged_clear(f);
        for (int i = 0; i < count; i++) {
            f->of = &packages[i];
            if (packages[i].fetched) disk_find_fetched(packages[i].folder, ".meta", packaged_found, f);
        }
        packaged_put(&made, f);
        if (known && (was.n != made.n || memcmp(was.s, made.s, was.n) != 0)) kept_wrong(KEPT_PACKAGED);
        if (kept_folder) kept_write(KEPT_PACKAGED, &key, "", 0, &made);
        free(was.s);
        free(made.s);
    }
    free(key.s);
}

// The files of every package of the project in `folder`
static packaged_files packaged_read(const char *folder)
{
    int count = 0;
    disk_package *packages = disk_packages(folder, &count);
    packaged_files f = {0};
    packaged_fetched(&f, packages, count);
    for (int i = 0; i < count; i++) {
        f.of = &packages[i];
        if (!packages[i].fetched) disk_find_multi(packages[i].folder, &(const char *){".meta"}, 1, packaged_found_own, &f);
    }
    f.of = NULL;
    disk_packages_free(packages, count);
    if (f.count > 1) qsort(f.items, (size_t)f.count, sizeof *f.items, compare_packaged);
    return f;
}

static const packaged_file *packaged_find(const packaged_files *f, const char *guid)
{
    int low = 0, high = f->count;
    while (low < high) {
        const int middle = low + (high - low) / 2;
        if (strcmp(f->items[middle].guid, guid) < 0) low = middle + 1;
        else high = middle;
    }
    return low < f->count && strcmp(f->items[low].guid, guid) == 0 ? &f->items[low] : NULL;
}

// The package's asset of a GUID that the project's own haven't got, or NULL for none
static asset *packaged_asset(project *p, const char *guid)
{
    if (!guid || strncmp(guid, "0000000000000000", 16) == 0) return NULL; // What the editor itself has
    if (!p->packaged) {
        char *folder = grab(p->project_length + 1);
        memcpy(folder, p->assets, p->project_length ? p->project_length - 1 : 0);
        p->packaged = grab(sizeof *p->packaged);
        p->packaged->files = packaged_read(folder);
        free(folder);
    }
    struct packaged *all = p->packaged;
    const packaged_file *f = packaged_find(&all->files, guid);
    if (!f) return NULL;
    asset *a = grab(sizeof *a);
    memcpy(a->guid, f->guid, sizeof a->guid);
    a->path = dup(f->path);
    a->local = dup(f->local);
    a->packaged = true;
    grow((void **)&all->assets, &all->capacity, all->count, sizeof *all->assets);
    all->assets[all->count++] = a;
    guid_table_insert(p, a);
    return a;
}

// A field holds the prefab `a`, so the match makes entities of it: a package's is then baked as the project's own are
static void packaged_field(project *p, asset *a)
{
    if (!a->packaged) return;
    struct packaged *all = p->packaged;
    for (int i = 0; i < all->held_count; i++) {
        if (all->held[i] == a) return;
    }
    grow((void **)&all->held, &all->held_capacity, all->held_count, sizeof *all->held);
    all->held[all->held_count++] = a;
}

// The Purr names of the packages' prefabs, among which a component's name is looked up in the text of one (written_name)
static void packaged_names(project *p)
{
    for (int i = 0; i < p->packaged->files.count; i++) {
        const char *local = p->packaged->files.items[i].local;
        if (!ends_with(local, ".prefab")) continue;
        grow((void **)&p->named, &p->named_capacity, p->named_count, sizeof *p->named);
        p->named[p->named_count++] = (asset_named){asset_name(local), asset_folders(local), false};
    }
    qsort(p->named, (size_t)p->named_count, sizeof *p->named, compare_named);
}

// ...without what each asset has (free_asset)
static void packaged_free(struct packaged *all)
{
    if (!all) return;
    for (int i = 0; i < all->count; i++) free(all->assets[i]);
    free(all->assets);
    free(all->held);
    packaged_clear(&all->files);
    free(all);
}
