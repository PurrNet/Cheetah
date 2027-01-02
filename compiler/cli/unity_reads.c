// What reading a Unity project takes from the disk, and the notes of it (unity_reads.h).

#include "unity_reads.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "folders.h"
#include "json.h"
#include "packages.h"
#include "sys.h"
#include "unity_assets.h"

#define FNV_START 0xCBF29CE484222325ull
#define FNV_PRIME 0x100000001B3ull

static void *grab(const size_t size)
{
    void *p = calloc(1, size ? size : 1);
    if (!p) abort();
    return p;
}

static char *dup_n(const char *s, const size_t n)
{
    char *out = grab(n + 1);
    memcpy(out, s, n);
    return out;
}

static void grow(void **items, int *capacity, const int count, const size_t size)
{
    if (count < *capacity) return;
    *capacity = *capacity ? *capacity * 2 : 64;
    *items = realloc(*items, (size_t)*capacity * size);
    if (!*items) abort();
}

static uint64_t hash_bytes(uint64_t h, const char *s, const size_t n)
{
    for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)s[i]) * FNV_PRIME;
    return h;
}

static uint64_t hash_path(const uint64_t h, const char *path)
{
    return hash_bytes(h, path, strlen(path) + 1);
}

// A place in a table of `capacity` (a power of two) for a hash whose low bits differ little
static uint32_t slot_of(const uint64_t hash, const int capacity)
{
    return (uint32_t)(hash ^ hash >> 32) & ((uint32_t)capacity - 1u);
}

// ---------------------------------------------------------------------------
// A walk of a folder

typedef struct walk_item {
    char *name;
    bool is_dir;
    int extension;
    uint64_t stamp;
} walk_item;

typedef struct walk {
    const char *const *extensions;
    const size_t *lengths;
    int extension_count;
    walk_item *items;
    int count, capacity;
} walk;

static int compare_walk_items(const void *a, const void *b)
{
    return strcmp(((const walk_item *)a)->name, ((const walk_item *)b)->name);
}

static void walk_entry(void *user, const folder_entry_info *entry)
{
    walk *w = user;
    const char *name = entry->name;
    const bool is_dir = entry->is_folder && !entry->is_link;
    const uint64_t stamp = is_dir || entry->is_gone ? 0 : sys_stamp_of(entry->version, entry->size);
    const size_t n = strlen(name);
    if (name[0] == '.' || (n && name[n - 1] == '~')) return;
    int extension = -1;
    for (int e = 0; !is_dir && e < w->extension_count && extension < 0; e++) {
        const size_t m = w->lengths[e];
        if (n > m && memcmp(name + n - m, w->extensions[e], m) == 0) extension = e;
    }
    if (!is_dir && extension < 0) return; // Neither kept nor sorted
    grow((void **)&w->items, &w->capacity, w->count, sizeof *w->items);
    w->items[w->count++] = (walk_item){dup_n(name, n), is_dir, extension, stamp};
}

static void walk_folder(const char *dir, const char *const *extensions, const int extension_count,
                        const disk_found_multi_fn found, void *user)
{
    size_t *lengths = grab((size_t)extension_count * sizeof *lengths);
    for (int i = 0; i < extension_count; i++) lengths[i] = strlen(extensions[i]);
    walk_item *todo = NULL;
    int count = 0, capacity = 0;
    grow((void **)&todo, &capacity, count, sizeof *todo);
    todo[count++] = (walk_item){dup_n(dir, strlen(dir)), true, -1, 0};
    while (count) {
        const walk_item item = todo[--count];
        if (item.is_dir) {
            walk w = {extensions, lengths, extension_count, NULL, 0, 0};
            char *folder = path_join(item.name, "");
            folder_entries(folder, walk_entry, &w);
            free(folder);
            if (w.count > 1) qsort(w.items, (size_t)w.count, sizeof *w.items, compare_walk_items);
            // Last first, so that a folder's contents come before its next sibling
            for (int i = w.count; i-- > 0;) {
                walk_item child = w.items[i];
                child.name = path_join(item.name, child.name);
                free(w.items[i].name);
                grow((void **)&todo, &capacity, count, sizeof *todo);
                todo[count++] = child;
            }
            free(w.items);
        } else found(user, item.name, item.extension, item.stamp);
        free(item.name);
    }
    free(todo);
    free(lengths);
}

// ---------------------------------------------------------------------------
// The one walk of disk_walk_begin

static const char *const walked_extensions[] = {".meta", ".prefab", ".unity", ".asset", ".inputactions"};
#define WALKED_EXTENSIONS ((int)(sizeof walked_extensions / sizeof walked_extensions[0]))

typedef struct walked_file {
    char *path; // From the folder
    int extension;
    uint64_t stamp, hash;
} walked_file;

static struct {
    int depth;
    char *dir; // Absolute, with a slash after it; as disk_walk_begin was given it, `given`
    char *given;
    walked_file *files; // In the walk's order
    int count, capacity;
    int *slots; // By path: the file's place and one, 0 for none
    int slot_count;
} walked;

static void walked_found(void *user, const char *path, const int extension, const uint64_t stamp)
{
    const char *local = path + *(const size_t *)user;
    grow((void **)&walked.files, &walked.capacity, walked.count, sizeof *walked.files);
    walked.files[walked.count++] = (walked_file){dup_n(local, strlen(local)), extension, stamp, hash_path(FNV_START, local)};
}

static char *whole_folder(const char *dir)
{
    char *absolute = path_absolute(dir);
    char *out = path_join(absolute, "");
    free(absolute);
    return out;
}

void disk_walk_begin(const char *dir)
{
    if (walked.depth++) return;
    walked.dir = whole_folder(dir);
    walked.given = path_join(dir, "");
    folder_look_begin(walked.dir, walked.given);
    size_t length = strlen(walked.dir);
    walk_folder(walked.dir, walked_extensions, WALKED_EXTENSIONS, walked_found, &length);
    walked.slot_count = 64;
    while (walked.slot_count < walked.count * 2) walked.slot_count *= 2;
    walked.slots = grab((size_t)walked.slot_count * sizeof *walked.slots);
    for (int i = 0; i < walked.count; i++) {
        uint32_t at = slot_of(walked.files[i].hash, walked.slot_count);
        while (walked.slots[at]) at = (at + 1u) & ((uint32_t)walked.slot_count - 1u);
        walked.slots[at] = i + 1;
    }
}

void disk_walk_end(void)
{
    if (!walked.depth || --walked.depth) return;
    folder_look_end();
    for (int i = 0; i < walked.count; i++) free(walked.files[i].path);
    free(walked.files);
    free(walked.slots);
    free(walked.dir);
    free(walked.given);
    memset(&walked, 0, sizeof walked);
}

// `path` from the walked folder, or NULL for one that isn't in it
static const char *walked_local(const char *path)
{
    if (!walked.depth) return NULL;
    size_t n = strlen(walked.dir);
    if (strncmp(path, walked.dir, n) == 0) return path + n;
    n = strlen(walked.given);
    return strncmp(path, walked.given, n) == 0 ? path + n : NULL;
}

static uint64_t stamp_of(const char *path)
{
    const char *local = walked_local(path);
    if (local) {
        const uint64_t hash = hash_path(FNV_START, local);
        for (uint32_t at = slot_of(hash, walked.slot_count); walked.slots[at]; at = (at + 1u) & ((uint32_t)walked.slot_count - 1u)) {
            const walked_file *f = &walked.files[walked.slots[at] - 1];
            if (f->hash == hash && strcmp(f->path, local) == 0) return f->stamp;
        }
    }
    return sys_file_stamp(path); // Of another kind, one Unity hides, or none
}

// The files of `extensions` under `dir`, from the walk where it is the walked folder and has all of those kinds
static void find_files(const char *dir, const char *const *extensions, const int count, const disk_found_multi_fn found, void *user)
{
    const char *local = walked_local(dir);
    int kinds[WALKED_EXTENSIONS];
    for (int k = 0; k < WALKED_EXTENSIONS; k++) kinds[k] = -1;
    int known = 0;
    for (int i = 0; local && !*local && i < count; i++) {
        for (int k = 0; k < WALKED_EXTENSIONS; k++) {
            if (kinds[k] < 0 && strcmp(extensions[i], walked_extensions[k]) == 0) {
                kinds[k] = i;
                known++;
                break;
            }
        }
    }
    if (known != count || !count) {
        walk_folder(dir, extensions, count, found, user);
        return;
    }
    for (int i = 0; i < walked.count; i++) {
        const walked_file *f = &walked.files[i];
        if (kinds[f->extension] < 0) continue;
        char *path = path_join(dir, f->path);
        found(user, path, kinds[f->extension], f->stamp);
        free(path);
    }
}

// ---------------------------------------------------------------------------
// The notes

typedef enum note_kind {
    NOTE_FILE = 'f',  // A file's stamp, 0 for none
    NOTE_THERE = 't', // Whether a file or a folder is there
    NOTE_FACTS = 'c', // What a file says, its source lines aside
    NOTE_NAMES = 'n', // Which files a folder has
    NOTE_WALK = 'w',  // ...and each one's stamp
    NOTE_SAYS = 's',  // Whether one of them has some words
    NOTE_DIRS = 'd',  // Which folders a folder has in it, links to one too
} note_kind;

typedef struct note {
    note_kind kind;
    char *of; // The path; a folder's with its extensions and words after it, each after a tab
    uint64_t value;
} note;

static struct {
    bool on;
    note *items;
    int count, capacity;
    int *slots;
    int slot_count;
} notes;

static atomic_bool notes_unsure; // A file that's there didn't read

static uint32_t note_slot(const note_kind kind, const char *of)
{
    return slot_of(hash_path((FNV_START ^ (uint64_t)kind) * FNV_PRIME, of), notes.slot_count);
}

static note *note_find(const note_kind kind, const char *of)
{
    if (!notes.slot_count) return NULL;
    for (uint32_t at = note_slot(kind, of); notes.slots[at]; at = (at + 1u) & ((uint32_t)notes.slot_count - 1u)) {
        note *n = &notes.items[notes.slots[at] - 1];
        if (n->kind == kind && strcmp(n->of, of) == 0) return n;
    }
    return NULL;
}

static void note_place(const int i)
{
    uint32_t at = note_slot(notes.items[i].kind, notes.items[i].of);
    while (notes.slots[at]) at = (at + 1u) & ((uint32_t)notes.slot_count - 1u);
    notes.slots[at] = i + 1;
}

// The first of a thing stays: what it was before anything was read of it
static void note_add(const note_kind kind, const char *of, const uint64_t value)
{
    if (note_find(kind, of)) return;
    if (strchr(of, '\n')) atomic_store(&notes_unsure, true); // A name the notes' text can't hold
    grow((void **)&notes.items, &notes.capacity, notes.count, sizeof *notes.items);
    notes.items[notes.count++] = (note){kind, dup_n(of, strlen(of)), value};
    if (notes.count * 2 <= notes.slot_count) {
        note_place(notes.count - 1);
        return;
    }
    notes.slot_count = notes.slot_count ? notes.slot_count * 2 : 256;
    free(notes.slots);
    notes.slots = grab((size_t)notes.slot_count * sizeof *notes.slots);
    for (int i = 0; i < notes.count; i++) note_place(i);
}

static void notes_clear(void)
{
    for (int i = 0; i < notes.count; i++) free(notes.items[i].of);
    free(notes.items);
    free(notes.slots);
    memset(&notes, 0, sizeof notes);
    atomic_store(&notes_unsure, false);
}

void disk_notes_begin(void)
{
    notes_clear();
    notes.on = true;
}

// `folder`, then each of `more` after a tab
static char *joined(const char *folder, const char *const *more, const int count)
{
    size_t length = strlen(folder) + 1;
    for (int i = 0; i < count; i++) length += strlen(more[i]) + 1;
    char *out = grab(length);
    char *at = out;
    for (int i = -1; i < count; i++) {
        const char *s = i < 0 ? folder : more[i];
        if (i >= 0) *at++ = '\t';
        memcpy(at, s, strlen(s));
        at += strlen(s);
    }
    return out;
}

char *disk_notes_end(size_t *size)
{
    *size = 0;
    char *out = NULL;
    if (!atomic_load(&notes_unsure)) {
        size_t length = 1;
        for (int i = 0; i < notes.count; i++) length += strlen(notes.items[i].of) + 19;
        out = grab(length);
        for (int i = 0; i < notes.count; i++) {
            const note *n = &notes.items[i];
            *size += (size_t)snprintf(out + *size, length - *size, "%c%016llx %s\n", (char)n->kind, (unsigned long long)n->value, n->of);
        }
    }
    notes_clear();
    return out;
}

// ---------------------------------------------------------------------------
// What each kind of note is of, now

typedef struct folder_hash {
    uint64_t value;
    bool stamped;
    disk_found_multi_fn found;
    disk_found_fn found_one;
    void *user;
} folder_hash;

static void hash_found(void *user, const char *path, const int extension, const uint64_t stamp)
{
    folder_hash *h = user;
    h->value = hash_path(h->value, path);
    if (h->stamped) h->value = (h->value ^ stamp) * FNV_PRIME;
    if (h->found) h->found(h->user, path, extension, stamp);
    if (h->found_one) h->found_one(h->user, path);
}

// What the text says but the numbers of its "line" and "lines" values. The quote before a name in a text's own
// contents is escaped, so none of those is taken for one.
static uint64_t facts_hash(const char *text, const size_t size)
{
    uint64_t h = FNV_START;
    const char *const end = text + size;
    for (const char *at = text; at < end;) {
        const char *quote = memchr(at, '"', (size_t)(end - at));
        if (!quote) quote = end;
        h = hash_bytes(h, at, (size_t)(quote - at));
        at = quote;
        if (at == end) break;
        const size_t left = (size_t)(end - at);
        const size_t named = left > 7 && memcmp(at, "\"line\":", 7) == 0 ? 7 : left > 8 && memcmp(at, "\"lines\":", 8) == 0 ? 8 : 0;
        h = hash_bytes(h, at, named ? named : 1);
        at += named ? named : 1;
        while (named && at < end && (*at == ' ' || (*at >= '0' && *at <= '9'))) at++;
    }
    return h;
}

typedef struct words_asked {
    const char *const *words;
    bool said;
} words_asked;

static void words_in(void *user, const char *path, const int extension, const uint64_t stamp)
{
    (void)extension;
    (void)stamp;
    words_asked *w = user;
    if (w->said) return;
    char *body = sys_read_file(path, NULL);
    if (!body && notes.on && sys_exists(path)) atomic_store(&notes_unsure, true);
    for (int i = 0; body && w->words[i] && !w->said; i++) {
        const char *word = w->words[i]; // One that starts with a line's end is said by the file's first line too
        w->said = strstr(body, word) != NULL || (*word == '\n' && strncmp(body, word + 1, strlen(word + 1)) == 0);
    }
    free(body);
}

static bool says_now(const char *dir, const char *extension, const char *const *words)
{
    words_asked w = {words, false};
    find_files(dir, &extension, 1, words_in, &w);
    return w.said;
}

typedef struct names {
    char **items;
    int count, capacity;
} names;

static void names_add(names *n, const char *name)
{
    grow((void **)&n->items, &n->capacity, n->count, sizeof *n->items);
    n->items[n->count++] = dup_n(name, strlen(name));
}

static void names_free(names *n)
{
    for (int i = 0; i < n->count; i++) free(n->items[i]);
    free(n->items);
    *n = (names){0};
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void folder_entry_found(void *user, const folder_entry_info *entry)
{
    if (entry->is_folder && entry->name[0] != '.') names_add(user, entry->name);
}

// The folders in `dir`, by name, and their hash
static uint64_t folders_in(const char *dir, names *out)
{
    *out = (names){0};
    char *folder = path_join(dir, "");
    folder_entries(folder, folder_entry_found, out);
    free(folder);
    if (out->count > 1) qsort(out->items, (size_t)out->count, sizeof *out->items, compare_names);
    uint64_t h = FNV_START;
    for (int i = 0; i < out->count; i++) h = hash_path(h, out->items[i]);
    return h;
}

// A line's end in a word asked for, as a note has it: a note is a line itself
#define NOTE_LINE '\x1F'

static void swap_ends(char *text, const char from, const char to)
{
    for (; *text; text++) {
        if (*text == from) *text = to;
    }
}

static bool note_same(const note_kind kind, char *of, const uint64_t value)
{
    if (kind == NOTE_FILE) return stamp_of(of) == value;
    if (kind == NOTE_THERE) return sys_exists(of) == (value != 0);
    if (kind == NOTE_FACTS) {
        size_t size = 0;
        char *body = sys_read_file(of, &size);
        const uint64_t now = body ? facts_hash(body, size) : 0;
        free(body);
        return now == value;
    }
    if (kind == NOTE_DIRS) {
        names in;
        const uint64_t now = folders_in(of, &in);
        names_free(&in);
        return now == value;
    }
    // A folder, and what follows it
    enum { PARTS = 16 };
    const char *parts[PARTS + 1] = {0};
    int count = 0;
    if (kind == NOTE_SAYS) swap_ends(of, NOTE_LINE, '\n');
    for (char *tab = strchr(of, '\t'); tab; tab = strchr(tab + 1, '\t')) {
        if (count == PARTS) return false;
        *tab = '\0';
        parts[count++] = tab + 1;
    }
    if (!count) return false;
    if (kind == NOTE_SAYS) return says_now(of, parts[0], parts + 1) == (value != 0);
    if (kind != NOTE_NAMES && kind != NOTE_WALK) return false;
    folder_hash h = {.value = FNV_START, .stamped = kind == NOTE_WALK};
    find_files(of, parts, count, hash_found, &h);
    return h.value == value;
}

bool disk_notes_same(const char *text, const size_t size)
{
    const char *const end = text + size;
    for (const char *at = text; at < end;) {
        const char *line = memchr(at, '\n', (size_t)(end - at));
        if (!line || line - at < 19 || at[17] != ' ') return false;
        char hex[17] = {0};
        memcpy(hex, at + 1, 16);
        char *stop = NULL;
        const uint64_t value = strtoull(hex, &stop, 16);
        if (*stop) return false;
        char *of = dup_n(at + 18, (size_t)(line - at) - 18);
        const bool same = note_same((note_kind)at[0], of, value);
        free(of);
        if (!same) return false;
        at = line + 1;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Reading

void disk_find(const char *dir, const char *extension, const disk_found_fn found, void *user)
{
    folder_hash h = {.value = FNV_START, .found_one = found, .user = user};
    find_files(dir, &extension, 1, hash_found, &h);
    if (!notes.on) return;
    char *of = joined(dir, &extension, 1);
    note_add(NOTE_NAMES, of, h.value);
    free(of);
}

void disk_find_multi(const char *dir, const char *const *extensions, const int count, const disk_found_multi_fn found, void *user)
{
    folder_hash h = {.value = FNV_START, .stamped = true, .found = found, .user = user};
    find_files(dir, extensions, count, hash_found, &h);
    if (!notes.on) return;
    char *of = joined(dir, extensions, count);
    note_add(NOTE_WALK, of, h.value);
    free(of);
}

void disk_note(const char *path)
{
    if (notes.on && !note_find(NOTE_FILE, path)) note_add(NOTE_FILE, path, stamp_of(path));
}

char *disk_read_noted(const char *path, size_t *size)
{
    char *body = sys_read_file(path, size);
    if (!body && sys_exists(path)) atomic_store(&notes_unsure, true);
    return body;
}

FILE *disk_open_noted(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f && sys_exists(path)) atomic_store(&notes_unsure, true);
    return f;
}

char *disk_read(const char *path, size_t *size)
{
    disk_note(path);
    return disk_read_noted(path, size);
}

FILE *disk_open(const char *path)
{
    disk_note(path);
    return disk_open_noted(path);
}

int64_t disk_mtime(const char *path)
{
    disk_note(path);
    return sys_mtime(path);
}

int64_t disk_size(const char *path)
{
    disk_note(path);
    return sys_file_size(path);
}

uint64_t disk_stamp(const char *path)
{
    disk_note(path);
    return stamp_of(path);
}

bool disk_exists(const char *path)
{
    const bool there = sys_exists(path);
    if (notes.on) note_add(NOTE_THERE, path, there);
    return there;
}

bool disk_is_dir(const char *path)
{
    const bool folder = sys_is_dir(path);
    if (notes.on) note_add(NOTE_THERE, path, folder);
    return folder;
}

typedef struct package_file {
    const char *path;
    size_t cache, name; // Where in it PackageCache's entries begin, and how long the package's name is with its '@'
    const char *rest;   // From the '/' after the hash
    char *found;
} package_file;

static void look_in_package(void *user, const char *entry, const bool is_dir)
{
    package_file *f = user;
    if (!is_dir || f->found || strncmp(entry, f->path + f->cache, f->name) != 0) return;
    const size_t size = f->cache + strlen(entry) + strlen(f->rest) + 1;
    char *path = grab(size);
    snprintf(path, size, "%.*s%s%s", (int)f->cache, f->path, entry, f->rest);
    if (disk_exists(path)) f->found = path;
    else free(path);
}

char *disk_package_now(const char *path)
{
    static const char cache[] = "Library/PackageCache/";
    const char *in = strstr(path, cache);
    if (!in) return NULL;
    in += sizeof cache - 1;
    const char *at = strchr(in, '@'), *rest = strchr(in, '/');
    if (!at || !rest || at > rest) return NULL;
    char *dir = grab((size_t)(in - path) + 1);
    memcpy(dir, path, (size_t)(in - path));
    dir[in - path] = '\0';
    package_file f = {path, (size_t)(in - path), (size_t)(at + 1 - in), rest, NULL};
    sys_list(dir, look_in_package, &f);
    free(dir);
    return f.found;
}

// ---------------------------------------------------------------------------
// The project's packages

typedef struct package_list {
    disk_package *items;
    int count, capacity;
} package_list;

static void package_add(package_list *list, const char *name, const size_t length, const char *folder, const bool fetched)
{
    char *own = dup_n(name, length);
    bool known = strcmp(own, "dev.purrnet.cheetah") == 0 || strcmp(own, "dev.purrnet.cheetah.generated") == 0;
    for (int i = 0; i < list->count && !known; i++) known = strcmp(list->items[i].name, own) == 0;
    if (known) {
        free(own);
        return;
    }
    grow((void **)&list->items, &list->capacity, list->count, sizeof *list->items);
    list->items[list->count++] = (disk_package){own, dup_n(folder, strlen(folder)), fetched};
}

// The JSON in a file, until json_release: NULL for none
static const json *json_in(const char *folder, const char *name)
{
    char *path = path_join(folder, name);
    size_t size = 0;
    char *text = disk_read(path, &size);
    const size_t mark = text && size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;
    const json *is = text ? json_parse(text + mark, size - mark) : NULL;
    free(text);
    free(path);
    return is;
}

// The package in `folder`, which is its package.json's name there, whatever the folder's
static void package_in(package_list *list, const char *folder)
{
    const char *name = json_str(json_get(json_in(folder, "package.json"), "name"));
    if (name && *name) package_add(list, name, strlen(name), folder, false);
    json_release();
}

disk_package *disk_packages(const char *project, int *count)
{
    package_list list = {0};
    char *packages = path_join(project, "Packages"), *cache = path_join(project, "Library/PackageCache");
    names folders;
    uint64_t hash = folders_in(packages, &folders);
    if (notes.on) note_add(NOTE_DIRS, packages, hash);
    for (int i = 0; i < folders.count; i++) {
        char *folder = path_join(packages, folders.items[i]);
        package_in(&list, folder);
        free(folder);
    }
    names_free(&folders);
    // "com.studio.props": "file:../../props", from the Packages folder
    const json *dependencies = json_get(json_in(packages, "manifest.json"), "dependencies");
    for (int i = 0; dependencies && dependencies->kind == JSON_OBJECT && i < dependencies->count; i++) {
        const char *at = json_str(dependencies->items[i]);
        if (!at || strncmp(at, "file:", 5) != 0) continue;
        at += 5;
        const bool whole = at[0] == '/' || at[0] == '\\' || (at[0] && at[1] == ':');
        char *named = whole ? dup_n(at, strlen(at)) : path_join(packages, at);
        char *folder = path_absolute(named);
        names_add(&folders, folder);
        free(folder);
        free(named);
    }
    json_release();
    for (int i = 0; i < folders.count; i++) package_in(&list, folders.items[i]);
    names_free(&folders);
    // com.studio.props@<hash>, or a module of the editor's without one
    hash = folders_in(cache, &folders);
    if (notes.on) note_add(NOTE_DIRS, cache, hash);
    for (int i = 0; i < folders.count; i++) {
        char *folder = path_join(cache, folders.items[i]);
        package_add(&list, folders.items[i], strcspn(folders.items[i], "@"), folder, true);
        free(folder);
    }
    names_free(&folders);
    free(cache);
    free(packages);
    *count = list.count;
    return list.items;
}

void disk_packages_free(disk_package *packages, const int count)
{
    for (int i = 0; i < count; i++) {
        free(packages[i].name);
        free(packages[i].folder);
    }
    free(packages);
}

void disk_find_fetched(const char *dir, const char *extension, const disk_found_fn found, void *user)
{
    folder_hash h = {.found_one = found, .user = user};
    find_files(dir, &extension, 1, hash_found, &h);
}

char *disk_read_facts(const char *path, size_t *size)
{
    size_t n = 0;
    char *body = disk_read_noted(path, &n);
    if (notes.on) note_add(NOTE_FACTS, path, body ? facts_hash(body, n) : 0);
    if (size) *size = n;
    return body;
}

bool disk_says(const char *dir, const char *extension, const char *const *words)
{
    const bool said = says_now(dir, extension, words);
    if (!notes.on) return said;
    int count = 0;
    while (words[count]) count++;
    const char **more = grab((size_t)(count + 1) * sizeof *more);
    more[0] = extension;
    for (int i = 0; i < count; i++) more[i + 1] = words[i];
    char *of = joined(dir, more, count + 1);
    swap_ends(of, '\n', NOTE_LINE);
    note_add(NOTE_SAYS, of, said);
    free(of);
    free(more);
    return said;
}

void disk_written(const char *path)
{
    note *n = notes.on ? note_find(NOTE_FILE, path) : NULL;
    if (n) n->value = sys_file_stamp(path);
}

// ---------------------------------------------------------------------------
// Whether Unity has compiled what is saved. Not noted: it is asked at each build, and nothing baked comes from it.

typedef struct newest_file {
    uint64_t written;
    uint64_t after; // Only one written after this counts
    char *path;
} newest_file;

static void newest_of(void *user, const char *path, const int extension, const uint64_t stamp)
{
    (void)extension;
    (void)stamp;
    newest_file *n = user;
    const uint64_t written = sys_file_written(path);
    if (written <= n->written || written <= n->after) return;
    n->written = written;
    free(n->path);
    n->path = grab(strlen(path) + 1);
    memcpy(n->path, path, strlen(path));
}

char *unity_csharp_saved_since(const char *assets)
{
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    char *assemblies = path_join(project, "Library/ScriptAssemblies"), *lowered = path_join(project, UNITY_CSHARP_FOLDER);
    newest_file compiled = {0}, saved = {0};
    walk_folder(assemblies, &(const char *){".dll"}, 1, newest_of, &compiled);
    if (compiled.path) {
        // An assembly that came out the same is left as it was, but the package writes a lowering's key at each compile
        walk_folder(lowered, &(const char *){".key"}, 1, newest_of, &compiled);
        saved.after = compiled.written;
        walk_folder(absolute, &(const char *){".cs"}, 1, newest_of, &saved);
    }
    char *out = NULL;
    if (saved.path) {
        const char *name = saved.path + strlen(project) + 1;
        out = grab(strlen(name) + 1);
        memcpy(out, name, strlen(name));
    }
    free(compiled.path);
    free(saved.path);
    free(assemblies);
    free(lowered);
    free(absolute);
    free(project);
    return out;
}
