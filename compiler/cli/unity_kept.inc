// What reading a Unity project made, kept beside the build for the next (part of unity_assets.c):
// it is used again where everything it was read from is as it was (unity_reads.h), and purr is the same.
// The bake (unity_kept_bake.inc) and which packages the assets need (unity_physics.inc) are kept so.
//
// A kept file is blocks: a text's length, a line's end, the text and a line's end; -1 for none. First what it was made
// with and the notes of what was read, then what was made, then its last block, which a file cut short doesn't have.

#define KEPT_FORMAT "purr kept 1"
#define KEPT_END "end"
#define KEPT_PACKAGES "packages.kept"

static char *kept_folder; // Where the build keeps what it reads, or NULL to keep nothing
static char kept_by[96];  // Which purr this is

void unity_assets_set_kept(const char *folder, const char *made_by)
{
    free(kept_folder);
    kept_folder = folder ? dup(folder) : NULL;
    snprintf(kept_by, sizeof kept_by, "%s", made_by ? made_by : "");
}

static char *kept_lender;

void unity_assets_set_lender(const char *folder)
{
    free(kept_lender);
    kept_lender = folder ? dup(folder) : NULL;
}

// PURR_KEPT_CHECK: what is kept is read again all the same, and has to be what it says
static bool kept_checked(void)
{
    const char *check = sys_env("PURR_KEPT_CHECK");
    return check && check[0] != '0';
}

static bool kept_failed; // ...and something wasn't, which fails the build

static void kept_wrong(const char *name)
{
    kept_failed = true;
    say_error("%s isn't what the project says now. What it was made from has a file, a folder or a "
              "setting that unity_reads.h took no note of", name);
}

static void block_n(text *t, const char *s, const size_t n)
{
    if (!s) {
        puts_(t, "-1\n");
        return;
    }
    putf(t, "%zu\n", n);
    put(t, s, n);
    puts_(t, "\n");
}

static void block(text *t, const char *s)
{
    block_n(t, s, s ? strlen(s) : 0);
}

static void block_number(text *t, const long long n)
{
    char said[32];
    snprintf(said, sizeof said, "%lld", n);
    block(t, said);
}

// A kept file being read: `at` is its next block
typedef struct kept {
    char *body;
    const char *at, *end;
    bool bad;
} kept;

// The next block, NULL for none or where the file isn't one of these any more (`bad`)
static const char *kept_next(kept *k, size_t *n)
{
    *n = 0;
    if (k->bad) return NULL;
    char *stop = NULL;
    const long long length = strtoll(k->at, &stop, 10);
    if (stop == k->at || *stop != '\n' || length < -1 || length > k->end - stop - 2) {
        k->bad = true;
        return NULL;
    }
    const char *s = stop + 1;
    k->at = s;
    if (length == -1) return NULL;
    k->at += length + 1;
    *n = (size_t)length;
    return s;
}

static char *kept_text(kept *k)
{
    size_t n = 0;
    const char *s = kept_next(k, &n);
    if (!s) return NULL;
    char *out = grab(n + 1);
    memcpy(out, s, n);
    return out;
}

static long long kept_number(kept *k)
{
    size_t n = 0;
    const char *s = kept_next(k, &n);
    if (!s) k->bad = true;
    return s ? strtoll(s, NULL, 10) : 0;
}

static char *kept_path(const char *name)
{
    return path_join(kept_folder, name);
}

// The file of `name`, where it was made with `key` and what was read then is as it was: `k` is at what was made. To
// free (k->body) either way.
static bool kept_open(const char *name, const text *key, kept *k)
{
    *k = (kept){0};
    if (!kept_folder) return false;
    char *path = kept_path(name);
    size_t size = 0;
    k->body = disk_read_noted(path, &size); // (no part of the project: what's made with it has no note of it)
    free(path);
    if (!k->body) return false;
    k->at = k->body;
    k->end = k->body + size;
    // Whole, or not at all
    const size_t tail = sizeof "3\n" KEPT_END "\n" - 1;
    if (size < tail || memcmp(k->end - tail, "3\n" KEPT_END "\n", tail) != 0) return false;
    size_t n = 0;
    const char *s = kept_next(k, &n);
    if (!s || n != sizeof KEPT_FORMAT - 1 || memcmp(s, KEPT_FORMAT, n) != 0) return false;
    s = kept_next(k, &n);
    if (!s || n != key->n || memcmp(s, key->s, n) != 0) return false;
    s = kept_next(k, &n);
    return s && disk_notes_same(s, n);
}

// Keeps `made` (blocks) as `name`, with the `notes` of what was read to make it. A file that can't be written is one
// less thing kept: the next build reads the project.
static void kept_write(const char *name, const text *key, const char *notes, const size_t size, const text *made)
{
    char *path = kept_path(name);
    text t = {0};
    block(&t, KEPT_FORMAT);
    block_n(&t, key->s, key->n);
    block_n(&t, notes, size);
    put(&t, made->s, made->n);
    block(&t, KEPT_END);
    text fresh = {0};
    putf(&fresh, "%s.new", path);
    if (!sys_write_file(fresh.s, t.s, t.n) || !sys_replace(fresh.s, path)) {
        sys_remove(fresh.s);
        sys_remove(path);
    }
    free(fresh.s);
    free(t.s);
    free(path);
}

// Keeps `made` as `name` with the notes taken, which end either way; `good`, whether it's to be used again.
static void kept_save(const char *name, const text *key, const text *made, const bool good)
{
    size_t size = 0;
    char *notes = disk_notes_end(&size);
    if (good && notes) {
        kept_write(name, key, notes, size, made);
    } else {
        char *path = kept_path(name);
        sys_remove(path);
        free(path);
    }
    free(notes);
}
