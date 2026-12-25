// Reading a project's prefabs and scenes ahead of the bake (unity_assets.c includes this)
//
// The bake takes them one after another, each made from what those before it left. Reading a file, looking in it for
// what the simulation has and parsing it need nothing of the others, and were half of the bake: 415 MB of text in a game
// of 1,479 prefabs and scenes. So threads do that for the files the bake comes to next, and it finds them read. What
// none has begun it reads itself, so a project is baked the same with and without them.

enum { AHEAD_BYTES = 64 * 1024 * 1024 }; // How much parsed YAML waits for the bake at the most, about

typedef enum ahead_state {
    AHEAD_WAITING, // Nobody has read it
    AHEAD_BEGUN,   // A thread is reading it
    AHEAD_READ,
    AHEAD_BAKES,   // The bake reads it itself, or has its YAML
} ahead_state;

typedef struct ahead_file {
    char *path; // What is read of the asset: the editor's unsaved copy, or its own file. NULL for no prefab or scene
    ahead_state state;
    bool scanned;        // Its scan is here to take
    uint32_t flags;      // ...what scan_unity_file says of it
    source_list sources; // ...and the prefabs it has instances of, where that's nothing
    bool parsed;
    yaml_file yaml;
} ahead_file;

typedef struct ahead {
    const project *p;
    ahead_file *files; // By the asset's place
    int count;
    int next, at;      // The next one for a thread, and the bake's
    size_t held;       // The YAML that waits for the bake
    bool over;
    sys_gate *gate;    // Over all of it that changes
    sys_thread *threads[MAX_READERS];
    int thread_count;
} ahead;

static void read_ahead(void *user)
{
    ahead *h = user;
    sys_gate_lock(h->gate);
    for (;;) {
        if (h->next < h->at) h->next = h->at;
        while (h->next < h->count && (!h->files[h->next].path || h->files[h->next].state != AHEAD_WAITING)) h->next++;
        if (h->over || h->next >= h->count) break;
        if (h->held >= AHEAD_BYTES) {
            sys_gate_wait(h->gate);
            continue;
        }
        ahead_file *f = &h->files[h->next++];
        f->state = AHEAD_BEGUN;
        sys_gate_unlock(h->gate);
        char *body = NULL;
        f->flags = scan_unity_file(f->path, &h->p->scan_guids, SCAN_RELEVANT_MASK, true, &f->sources, &body);
        f->parsed = body && yaml_read(body, &f->yaml); // Where it isn't YAML the bake reads it again, and says so
        free(body);
        sys_gate_lock(h->gate);
        f->state = AHEAD_READ;
        f->scanned = true;
        if (f->parsed) h->held += f->yaml.approx_bytes;
        sys_gate_wake(h->gate);
    }
    sys_gate_unlock(h->gate);
}

// `a` as a thread read it, waited for where one is at it; NULL where none is, and then none will
static ahead_file *ahead_of(const project *p, const asset *a)
{
    ahead *h = p->ahead;
    const asset_group *bake = &p->groups[META_BAKE];
    if (!h || a < bake->items || a >= bake->items + h->count) return NULL;
    ahead_file *f = &h->files[a - bake->items];
    if (!f->path) return NULL;
    sys_gate_lock(h->gate);
    while (f->state == AHEAD_BEGUN) sys_gate_wait(h->gate);
    const bool read = f->state == AHEAD_READ;
    if (f->state == AHEAD_WAITING) f->state = AHEAD_BAKES;
    sys_gate_unlock(h->gate);
    return read ? f : NULL;
}

// Its YAML, if a thread parsed it, becomes the asset's: false where the bake has to read it
static bool ahead_yaml(const project *p, asset *a)
{
    ahead_file *f = ahead_of(p, a);
    if (!f || !f->parsed) return false;
    a->yaml = f->yaml;
    f->yaml = (yaml_file){0};
    f->parsed = false;
    ahead *h = p->ahead;
    sys_gate_lock(h->gate);
    h->held -= a->yaml.approx_bytes;
    sys_gate_wake(h->gate);
    sys_gate_unlock(h->gate);
    return true;
}

// What scan_unity_file says of it for asset_contains, once
static bool ahead_scan(const project *p, const asset *a, uint32_t *flags, source_list *sources)
{
    ahead_file *f = ahead_of(p, a);
    if (!f || !f->scanned) return false;
    *flags = f->flags;
    *sources = f->sources;
    f->sources = (source_list){0};
    f->scanned = false;
    return true;
}

// The bake is at the asset of place `at`: none before it is worth reading ahead
static void ahead_at(const project *p, const int at)
{
    if (!p->ahead) return;
    sys_gate_lock(p->ahead->gate);
    p->ahead->at = at;
    sys_gate_unlock(p->ahead->gate);
}

// Begins, for the prefabs and scenes of `p`: each is noted here, as only this thread can (unity_reads.h)
static void ahead_begin(project *p)
{
    const asset_group *bake = &p->groups[META_BAKE];
    const char *limit = sys_env("PURR_JOBS");
    const long jobs = limit ? strtol(limit, NULL, 10) : sys_processors();
    if (jobs < 2 || bake->count < 2) return;
    ahead *h = grab(sizeof *h);
    *h = (ahead){.p = p, .files = grab(sizeof *h->files * (size_t)bake->count), .count = bake->count, .gate = sys_gate_new()};
    int files = 0;
    for (int i = 0; i < bake->count; i++) {
        const asset *a = &bake->items[i];
        if (!ends_with(a->path, ".prefab") && !ends_with(a->path, ".unity")) continue;
        char *copy = unsaved_path_of(p, a);
        if (copy && !disk_exists(copy)) {
            free(copy);
            copy = NULL;
        }
        h->files[i].path = copy ? copy : dup(a->path);
        disk_note(h->files[i].path);
        files++;
    }
    p->ahead = h;
    for (int i = 0; i < MAX_READERS && i < jobs - 1 && i < files - 1; i++) {
        sys_thread *t = sys_thread_start(read_ahead, h);
        if (t) h->threads[h->thread_count++] = t;
    }
}

static void ahead_end(project *p)
{
    ahead *h = p->ahead;
    if (!h) return;
    sys_gate_lock(h->gate);
    h->over = true;
    sys_gate_wake(h->gate);
    sys_gate_unlock(h->gate);
    for (int i = 0; i < h->thread_count; i++) sys_thread_join(h->threads[i]);
    for (int i = 0; i < h->count; i++) {
        ahead_file *f = &h->files[i];
        if (f->parsed) yaml_free(&f->yaml);
        free(f->sources.guids);
        free(f->sources.buckets);
        free(f->path);
    }
    sys_gate_free(h->gate);
    free(h->files);
    free(h);
    p->ahead = NULL;
}
