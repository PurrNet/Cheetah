// Included by build.c. What a game's or a package's own C includes that own_files_of doesn't list: a header outside its
// folder ("../shared/rules.h"), in a package or a hidden folder inside it, or of another extension. Every stamp and hash
// that counts the folder's C counts these too, or a change to one builds nothing.
//
// Only a quoted include found from the including file's folder, which is where the compiler looks first: the
// installation's headers are stamped apart (b->headers), and one named by a macro isn't followed.

// The quoted names a file includes, as they were when its stamp was `stamp`: a run looks at every file several times a
// second, and reads only those that changed. Used from the thread that builds alone.
typedef struct c_file_includes {
    char *path;
    uint64_t stamp;
    file_list names;
} c_file_includes;

static struct {
    c_file_includes *items; // Not a VEC, whose memory is the build's and goes when the next one starts
    int count;
} c_read;
static int c_read_next; // Files come in one order each time, so the next one asked for is most often here

// The first `len` bytes of `start`, then `rest`.
static char *text_joined(const char *start, const size_t len, const char *rest)
{
    const size_t more = strlen(rest);
    char *out = malloc(len + more + 1u);
    if (!out) abort();
    memcpy(out, start, len);
    memcpy(out + len, rest, more + 1u);
    return out;
}

static void read_c_includes(const char *path, file_list *names)
{
    char *text = sys_read_file(path, NULL);
    for (const char *p = text; p && *p;) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#') {
            p++;
            while (*p == ' ' || *p == '\t') p++;
            static const char *const words[] = {"include_next", "include", "import", "embed"};
            for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
                const size_t n = strlen(words[i]);
                if (strncmp(p, words[i], n) != 0) continue;
                p += n;
                while (*p == ' ' || *p == '\t') p++;
                const size_t len = *p == '"' ? strcspn(p + 1, "\"\r\n") : 0;
                if (len > 0 && p[1 + len] == '"') {
                    char *name = text_joined(p + 1, len, "");
                    add_file(names, name);
                    free(name);
                }
                break;
            }
        }
        const char *end = strchr(p, '\n');
        p = end ? end + 1 : NULL;
    }
    free(text);
}

static const file_list *c_includes_of(const char *path)
{
    const uint64_t stamp = sys_file_stamp(path);
    int at = -1;
    for (int i = 0; i < c_read.count && at < 0; i++) {
        const int k = (c_read_next + i) % c_read.count;
        if (strcmp(c_read.items[k].path, path) == 0) at = k;
    }
    if (at < 0) {
        at = c_read.count;
        c_read.items = realloc(c_read.items, sizeof *c_read.items * (size_t)(at + 1));
        if (!c_read.items) abort();
        c_read.items[c_read.count++] = (c_file_includes){.path = copy_text(path)};
    }
    c_read_next = at + 1;
    c_file_includes *file = &c_read.items[at];
    if (!stamp || file->stamp != stamp) {
        free_files(&file->names);
        read_c_includes(path, &file->names);
        file->stamp = stamp;
    }
    return &file->names;
}

// `path` with its "." and ".." taken out, and '/' alone between folders.
static char *without_dots(const char *path)
{
    char *out = copy_text(path);
    for (char *p = out; *p; p++) {
        if (*p == '\\') *p = '/';
    }
    size_t len = 0;
    for (const char *p = out; *p;) {
        const size_t n = strcspn(p, "/");
        const char *next = p[n] ? p + n + 1 : p + n;
        if (n == 1 && p[0] == '.') {
            p = next;
            continue;
        }
        if (n == 2 && p[0] == '.' && p[1] == '.' && len > 0) {
            size_t back = len - 1; // Its last '/'
            while (back > 0 && out[back - 1] != '/') back--;
            const bool up = len - back == 3 && out[back] == '.' && out[back + 1] == '.';
            if (!up && back > 0) {
                len = back;
                p = next;
                continue;
            }
        }
        memmove(out + len, p, n);
        len += n;
        if (p[n]) out[len++] = '/';
        p = next;
    }
    out[len] = '\0';
    return out;
}

// Whether own_files_of(folder, extensions) lists `path` if it's there. Both without dots, `folder` ending in '/'.
static bool own_file_listed(const char *folder, const char *path, const char *const *extensions)
{
    const size_t prefix = strlen(folder);
    if (strncmp(path, folder, prefix) != 0) return false;
    bool wanted = false;
    for (int i = 0; extensions[i] && !wanted; i++) wanted = has_extension(path, extensions[i]);
    for (const char *p = path + prefix; wanted && (p = strchr(p, '/')); p++) {
        const char *name = p;
        while (name > path && name[-1] != '/') name--;
        if (name[0] == '.') return false;
        char *inner = text_joined(path, (size_t)(p + 1 - path), "");
        wanted = !folder_has_file(inner, PACKAGES_FILE);
        free(inner);
    }
    return wanted;
}

typedef struct c_outside {
    file_list files; // Each once, in the order the folder's C reaches them
    file_list names; // ...and as the first file that includes it writes it, the same on every machine
} c_outside;

static void free_c_outside(c_outside *outside)
{
    free_files(&outside->files);
    free_files(&outside->names);
}

// What the C in `folder` includes, itself or through what it includes, that own_files_of(folder, listed) leaves out.
static c_outside c_outside_of(const char *folder, const char *const *listed)
{
    static const char *const c_extensions[] = {".c",   ".cpp", ".cc",  ".cxx", ".h", ".hpp",
                                               ".hh", ".hxx", ".inl", ".inc", NULL};
    c_outside out = {0};
    file_list own = own_files_of(folder, c_extensions);
    if (own.count == 0) return out;
    qsort(own.items, (size_t)own.count, sizeof(char *), path_order);
    char *with_slash = path_join(folder, "");
    char *base = without_dots(with_slash);
    free(with_slash);
    for (int i = 0; i < own.count + out.files.count; i++) {
        const char *from = i < own.count ? own.items[i] : out.files.items[i - own.count];
        const char *slash = strrchr(from, '/');
        const size_t dir = slash ? (size_t)(slash + 1 - from) : 0;
        const file_list *names = c_includes_of(from);
        for (int k = 0; k < names->count; k++) {
            const char *name = names->items[k];
            const bool rooted = name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':');
            char *written = text_joined(from, rooted ? 0 : dir, name);
            char *path = without_dots(written);
            free(written);
            bool known = own_file_listed(base, path, listed) || strstr(path, "/.purr/"); // What purr makes there
            for (int j = 0; j < out.files.count && !known; j++) known = strcmp(out.files.items[j], path) == 0;
            if (!known && sys_exists(path) && !sys_is_dir(path)) {
                add_file(&out.files, path);
                add_file(&out.names, name);
            }
            free(path);
        }
    }
    free(base);
    free_files(&own);
    return out;
}

static uint64_t hash_c_outside(uint64_t h, const char *folder, const char *const *listed)
{
    c_outside outside = c_outside_of(folder, listed);
    for (int i = 0; i < outside.files.count; i++) h = hash_file(h, outside.files.items[i]);
    free_c_outside(&outside);
    return h;
}
