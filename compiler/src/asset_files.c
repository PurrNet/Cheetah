// The files `asset` declarations resolve to (see asset_files.h): found from
// the declaring file, read once each, hashed and decoded, with what's wrong
// said at the declaration in words that say what to write.

#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE // popen and pclose under strict C
#endif

#include "asset_files.h"

#include "fbx_files.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "asset_import_cache.h"
#include "build_threads.h"
#include "folders.h"
#include "image_files.h"
#include "sha256.h"
#include "purr/sha256.h"
#include "purr/skinned_data.h"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

// ---------------------------------------------------------------------------
// Files read, kept by path: a server that checks a game at every keystroke
// reads and decodes each once, until its size or time changes.

typedef struct read_file {
    char *path;
    unsigned long long size, modified;
    bool changed; // A file notification overrides matching size/time metadata
    // Its bytes, or NULL for a file taken as the game's record has it (file_known), whose hash is the record's and
    // whose `len` its size: file_bytes reads them where something wants them
    uint8_t *data;
    size_t len;
    uint8_t hash[32];
    bool recorded;         // Taken from the record, or read long enough after it was written to go in it
    bool decoded;          // Tried as an image...
    purr_png_image image;  // ...and what it gave (pixels NULL when it doesn't decode)
    char image_why[256];
    bool utf8_known, utf8; // Whether its bytes are UTF-8 text
    // Tried as a mesh, and what it gave: the mesh, or why not. A .gltf's buffers can be files beside it, so
    // what was read holds while those are as they were (`sides`)
    bool mesh_tried, mesh_ok;
    mesh_file mesh;
    char mesh_why[256], mesh_note[256];
    bool tangent_tried, tangent_ok;
    mesh_file tangent_mesh; // Typed static float4-tangent consumers only; canonical mesh stays unsplit
    char tangent_why[256], tangent_note[256];
    struct mesh_side *sides;
    int side_count;
    bool skin_tried, skin_ok;
    uint8_t *skin;
    uint32_t skin_size;
    mesh_file skin_mesh;
    char skin_why[256], skin_note[256];
    struct mesh_side *skin_sides;
    int skin_side_count;
    // What the cache had of it as a mesh and as a skinned model, read ahead with the other files'
    // (asset_files_decode_ahead) into `mesh`, and `skin` and `skin_mesh`: read_item takes each as its own where it
    // would have read the same entry (`*_ahead_key`), marking it used where that's due (`*_ahead_old`)
    bool models_sought;
    bool mesh_ahead, mesh_ahead_old, skin_ahead, skin_ahead_old;
    uint8_t mesh_ahead_key[32], skin_ahead_key[32];
    // ...and of the mesh read ahead with tangents made for it, in `tangent_mesh`, which asset_mesh_tangents takes
    bool tangent_ahead, tangent_ahead_old;
    uint8_t tangent_ahead_key[32];
    // ...and some of its parts, a [Parts] declaration's each (asset_files_parts_ahead), until read_item takes them
    struct parts_read *parts_ahead;
    int parts_ahead_count;
} read_file;

typedef struct parts_read {
    uint8_t key[32]; // The cache's entry
    uint8_t *bytes;  // The model, validated
    uint32_t size;
    mesh_file mesh;  // Its geometry (skin_geometry)
    bool old;        // The entry is due its mark of use
} parts_read;

typedef struct mesh_side {
    char *path;
    unsigned long long size, modified;
} mesh_side;

static struct {
    read_file *items;
    int count, cap;
    int *slots; // By a path's hash (path_hash): 1 + its item, or 0. A big game names thousands of files
    int slot_count;
} files;
static bool use_build_cache;

// Of a path as asset_path_same compares one: either separator, and no case
static uint32_t path_hash(const char *path)
{
    uint32_t h = 2166136261u;
    for (const char *p = path; *p; p++) h = (h ^ (uint32_t)(*p == '\\' ? '/' : tolower((unsigned char)*p))) * 16777619u;
    return h;
}

static void files_index(const int item)
{
    uint32_t s = path_hash(files.items[item].path) & (uint32_t)(files.slot_count - 1);
    while (files.slots[s]) s = (s + 1u) & (uint32_t)(files.slot_count - 1);
    files.slots[s] = item + 1;
}

// The table's entry for `path`, or NULL
static read_file *files_find(const char *path)
{
    if (!files.slot_count) return NULL;
    for (uint32_t s = path_hash(path) & (uint32_t)(files.slot_count - 1);; s = (s + 1u) & (uint32_t)(files.slot_count - 1)) {
        if (!files.slots[s]) return NULL;
        read_file *f = &files.items[files.slots[s] - 1];
        if (asset_path_same(f->path, path)) return f;
    }
}

void asset_files_use_build_cache(const bool enabled)
{
    use_build_cache = enabled;
}

static char *copy_cstr(const char *s)
{
    char *out = malloc(strlen(s) + 1);
    if (!out) abort();
    strcpy(out, s);
    return out;
}

// A new entry for `path`, which has none
static read_file *files_add(const char *path)
{
    if (files.count == files.cap) {
        files.cap = files.cap ? files.cap * 2 : 16;
        files.items = realloc(files.items, sizeof *files.items * (size_t)files.cap);
        if (!files.items) abort();
    }
    read_file *f = &files.items[files.count++];
    memset(f, 0, sizeof *f);
    f->path = copy_cstr(path);
    if (files.count * 2 > files.slot_count) { // Under half full
        files.slot_count = files.slot_count ? files.slot_count * 2 : 64;
        free(files.slots);
        files.slots = calloc((size_t)files.slot_count, sizeof *files.slots);
        if (!files.slots) abort();
        for (int i = 0; i < files.count; i++) files_index(i);
    } else files_index(files.count - 1);
    return f;
}

static void forget_mesh(read_file *f)
{
    if (f->tangent_ok || f->tangent_ahead) mesh_file_free(&f->tangent_mesh);
    f->tangent_tried = f->tangent_ok = f->tangent_ahead = false;
    if (f->mesh_ok || f->mesh_ahead) mesh_file_free(&f->mesh);
    f->mesh_ahead = false;
    for (int i = 0; i < f->side_count; i++) free(f->sides[i].path);
    free(f->sides);
    f->sides = NULL;
    f->side_count = 0;
    f->mesh_tried = f->mesh_ok = false;
}

static void forget_parts(read_file *f)
{
    for (int i = 0; i < f->parts_ahead_count; i++) {
        mesh_file_free(&f->parts_ahead[i].mesh);
        purr_skinned_data_free(f->parts_ahead[i].bytes);
    }
    free(f->parts_ahead);
    f->parts_ahead = NULL;
    f->parts_ahead_count = 0;
}

static void forget_skin(read_file *f)
{
    if (f->skin_ok || f->skin_ahead) mesh_file_free(&f->skin_mesh);
    f->skin_ahead = false;
    purr_skinned_data_free(f->skin);
    for (int i = 0; i < f->skin_side_count; i++) free(f->skin_sides[i].path);
    free(f->skin_sides);
    f->skin = NULL;
    f->skin_sides = NULL;
    f->skin_side_count = 0;
    f->skin_tried = f->skin_ok = false;
}

static void forget_file(read_file *f)
{
    forget_mesh(f);
    forget_skin(f);
    forget_parts(f);
    free(f->path);
    free(f->data);
    free(f->image.pixels);
    memset(f, 0, sizeof *f);
}

void asset_files_forget(void)
{
    for (int i = 0; i < files.count; i++) forget_file(&files.items[i]);
    free(files.items);
    free(files.slots);
    memset(&files, 0, sizeof files);
}

void asset_files_changed(const char *path)
{
    for (int i = 0; i < files.count; i++) {
        read_file *f = &files.items[i];
        if (asset_path_same(f->path, path) || asset_path_under(f->path, path)) f->changed = true;
        for (int k = 0; k < f->side_count && !f->changed; k++) {
            if (asset_path_same(f->sides[k].path, path) || asset_path_under(f->sides[k].path, path)) f->changed = true;
        }
        for (int k = 0; k < f->skin_side_count && !f->changed; k++) {
            if (asset_path_same(f->skin_sides[k].path, path) || asset_path_under(f->skin_sides[k].path, path)) f->changed = true;
        }
    }
}

// ---------------------------------------------------------------------------
// The game's record of its files (asset_files.h, asset_files_trust): each one's path, size, last-write time and
// SHA-256, as a build read it. A file that is as recorded is taken to have the recorded bytes.

typedef struct known_file {
    char *path;
    unsigned long long size, modified;
    uint8_t hash[32];
} known_file;

static struct {
    known_file *items;
    int count, cap;
    int *slots; // By a path's hash: 1 + its item, or 0
    int slot_count;
    bool on;
} known;

#define TIMES_FILE ".purr/assets.times"
static const char times_head[] = "purr asset files 1";
static void hex_of(const uint8_t hash[32], char out[65]);

// A file's text, the arena's: NULL for none
static char *read_whole(const char *path, size_t *size)
{
    FILE *in = fopen(path, "rb");
    if (!in) return NULL;
    sb text = {0};
    char part[65536];
    size_t n;
    sb_putn(&text, "", 0);
    while ((n = fread(part, 1, sizeof part, in)) > 0) sb_putn(&text, part, n);
    fclose(in);
    *size = text.len;
    return text.data;
}

static void known_forget(void)
{
    for (int i = 0; i < known.count; i++) free(known.items[i].path);
    free(known.items);
    free(known.slots);
    memset(&known, 0, sizeof known);
}

static const known_file *known_find(const char *path)
{
    if (!known.slot_count) return NULL;
    for (uint32_t s = path_hash(path) & (uint32_t)(known.slot_count - 1);; s = (s + 1u) & (uint32_t)(known.slot_count - 1)) {
        if (!known.slots[s]) return NULL;
        const known_file *k = &known.items[known.slots[s] - 1];
        if (asset_path_same(k->path, path)) return k;
    }
}

static char *times_path(const char *game_folder)
{
    char *path = malloc(strlen(game_folder) + sizeof "/" TIMES_FILE);
    if (!path) abort();
    snprintf(path, strlen(game_folder) + sizeof "/" TIMES_FILE, "%s/" TIMES_FILE, game_folder);
    return path;
}

void asset_files_trust(const char *game_folder)
{
    known_forget();
    if (!game_folder) return;
    known.on = true;
    char *path = times_path(game_folder);
    size_t size = 0;
    char *text = read_whole(path, &size);
    free(path);
    if (!text) return;
    // A line a file after the first: 64 hex digits, its size, its time, then its path to the line's end. Anything
    // else ends the reading, with what was read before it kept: each line stands alone.
    const char *p = text, *end = text + size;
    const size_t head = sizeof times_head - 1;
    if (size < head + 1 || memcmp(p, times_head, head) != 0 || p[head] != '\n') return;
    p += head + 1;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        if (!line_end || line_end - p < 70) break;
        known_file k = {0};
        bool ok = true;
        for (int i = 0; i < 32 && ok; i++) {
            unsigned byte = 0;
            for (int d = 0; d < 2; d++) {
                const char c = p[i * 2 + d];
                const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
                ok = ok && v >= 0;
                byte = byte * 16u + (unsigned)(v < 0 ? 0 : v);
            }
            k.hash[i] = (uint8_t)byte;
        }
        const char *q = p + 64;
        for (int word = 0; word < 2 && ok; word++) {
            ok = q < line_end && *q == ' ';
            q++;
            unsigned long long value = 0;
            const char *digits = q;
            while (q < line_end && *q >= '0' && *q <= '9') value = value * 10u + (unsigned long long)(*q++ - '0');
            ok = ok && q > digits;
            if (word == 0) k.size = value;
            else k.modified = value;
        }
        ok = ok && q < line_end && *q == ' ' && line_end - q > 1;
        if (!ok) break;
        k.path = malloc((size_t)(line_end - q));
        if (!k.path) abort();
        memcpy(k.path, q + 1, (size_t)(line_end - q - 1));
        k.path[line_end - q - 1] = '\0';
        if (known.count == known.cap) {
            known.cap = known.cap ? known.cap * 2 : 256;
            known.items = realloc(known.items, sizeof *known.items * (size_t)known.cap);
            if (!known.items) abort();
        }
        known.items[known.count++] = k;
        p = line_end + 1;
    }
    known.slot_count = 64;
    while (known.slot_count < known.count * 2) known.slot_count *= 2;
    known.slots = calloc((size_t)known.slot_count, sizeof *known.slots);
    if (!known.slots) abort();
    for (int i = 0; i < known.count; i++) {
        uint32_t s = path_hash(known.items[i].path) & (uint32_t)(known.slot_count - 1);
        while (known.slots[s]) s = (s + 1u) & (uint32_t)(known.slot_count - 1);
        known.slots[s] = i + 1;
    }
}

// Whether the record has the file at `path` as it is now, and its hash then
static bool file_known(const char *path, const unsigned long long size, const unsigned long long modified, uint8_t hash[32])
{
    if (!known.on || !use_build_cache) return false;
    const known_file *k = known_find(path);
    if (!k || k->size != size || k->modified != modified) return false;
    memcpy(hash, k->hash, 32);
    return true;
}

void asset_files_save_times(const char *game_folder)
{
    if (!game_folder || !known.on) return;
    sb text = {0};
    sb_printf(&text, "%s\n", times_head);
    int listed = 0;
    for (int i = 0; i < files.count; i++) {
        const read_file *f = &files.items[i];
        if (!f->recorded || f->changed || strchr(f->path, '\n')) continue;
        char hex[65];
        hex_of(f->hash, hex);
        sb_printf(&text, "%s %llu %llu %s\n", hex, f->size, f->modified, f->path);
        listed++;
    }
    char *path = times_path(game_folder);
    size_t was_size = 0;
    char *was = read_whole(path, &was_size);
    const bool same = was && was_size == text.len && memcmp(was, text.data, text.len) == 0;
    // Beside the hashes' file, which makes .purr/ as purr does (asset_files_save_hashes): no folder, no record
    if (!same && (listed || was)) {
        FILE *out = fopen(path, "wb");
        if (out) {
            fwrite(text.data, 1, text.len, out);
            fclose(out);
        }
    }
    free(path);
}

// The table's entry for the file at `path`, which is `size` bytes, last written at `modified`. `read` says whether
// it holds the file as it is; one that doesn't is new or emptied, for read_into. `told` says whether it was
// emptied for having been said to have changed (asset_files_changed), which its size and time don't answer.
static read_file *file_entry(const char *path, const unsigned long long size, const unsigned long long modified, bool *read,
                             bool *told)
{
    read_file *f = files_find(path);
    *read = f && !f->changed && f->size == size && f->modified == modified;
    *told = f && f->changed;
    if (*read) return f;
    if (!f) f = files_add(path);
    else {
        char *kept = f->path;
        f->path = NULL;
        forget_file(f);
        f->path = kept;
    }
    return f;
}

// Reads the file at `path` into its emptied entry `f`: its bytes and their hash. False when it can't be opened. It
// touches nothing but `f`, so several files are read at once (asset_files_decode_ahead).
static bool read_data(read_file *f, const char *path, const unsigned long long size)
{
    FILE *in = fopen(path, "rb");
    if (!in) return false;
    f->data = malloc(size > 0 ? (size_t)size : 1u);
    if (!f->data) abort();
    f->len = fread(f->data, 1, (size_t)size, in);
    fclose(in);
    return true;
}

static bool read_into(read_file *f, const char *path, const unsigned long long size, const unsigned long long modified)
{
    const unsigned long long before = asset_cache_now();
    unsigned long long written; // `modified` tells versions apart and is no time (file_version.h)
    const bool timed = folder_file_info(path, NULL, &written);
    if (!read_data(f, path, size)) return false;
    f->size = size;
    f->modified = modified;
    purr_sha256_of(f->data, f->len, f->hash);
    // For the record where a later write would have moved its time: read two seconds or more after the last one
    // (what the coarsest file system's times tell apart), and whole
    f->recorded = f->len == size && timed && written <= before && before - written >= 2u * asset_cache_second();
    return true;
}

// Takes the emptied entry `f` from the record: its hash, with no bytes read
static void take_known(read_file *f, const unsigned long long size, const unsigned long long modified, const uint8_t hash[32])
{
    f->size = size;
    f->modified = modified;
    f->len = (size_t)size;
    memcpy(f->hash, hash, 32);
    f->recorded = true;
}

// The file at `path`: NULL when there's none. Its hash is known; its bytes are there unless it was taken from the
// record (file_bytes reads them). They stay until the file changes or asset_files_forget.
static read_file *read_at(const char *path)
{
    unsigned long long size = 0, modified = 0;
    if (!folder_file_version(path, &size, &modified)) return NULL;
    bool read, told;
    read_file *f = file_entry(path, size, modified, &read, &told);
    if (read) return f;
    uint8_t hash[32];
    if (!told && file_known(path, size, modified, hash)) {
        take_known(f, size, modified, hash);
        return f;
    }
    return read_into(f, path, size, modified) ? f : NULL;
}

// The entry of a file that read_at has given since it last changed, without asking the system for it again: NULL
// for one never read, or that couldn't be
static read_file *file_had(const char *path)
{
    read_file *f = files_find(path);
    return f && !f->changed && (f->data || f->recorded) ? f : NULL;
}

// The bytes of a file taken from the record, read now: false when it can't be opened. They're hashed as any are,
// so a file that isn't what the record said (written again inside its time's precision, or with its time put
// back) is what it is from here on, in the record too.
static bool file_bytes(read_file *f)
{
    if (f->data) return true;
    if (f->recorded) {
        // The record's hash is theirs, while the file is the one it was made of still: a big game's meshes are
        // hundreds of megabytes, which every build reads and none has to hash again
        unsigned long long size, modified;
        if (!read_data(f, f->path, f->size)) return false;
        if (f->len == f->size && folder_file_version(f->path, &size, &modified) && size == f->size && modified == f->modified) return true;
        free(f->data);
        f->data = NULL;
    }
    return read_into(f, f->path, f->size, f->modified);
}

// The file at `path` with its bytes: NULL when there's none, or it can't be read.
static read_file *read_bytes_at(const char *path)
{
    read_file *f = read_at(path);
    return f && file_bytes(f) ? f : NULL;
}

bool asset_file_hash(const char *path, uint8_t hash[32])
{
    const read_file *f = read_at(path);
    if (!f) return false;
    memcpy(hash, f->hash, 32);
    return true;
}

typedef struct bytes_hash {
    const uint8_t *bytes;
    size_t size;
    uint8_t hash[32];
} bytes_hash;

static struct {
    bytes_hash *items;
    int count, cap;
} bytes_hashes;

void asset_bytes_hash(const uint8_t *bytes, const size_t size, uint8_t hash[32])
{
    for (int i = 0; i < bytes_hashes.count; i++) {
        if (bytes_hashes.items[i].bytes == bytes && bytes_hashes.items[i].size == size) {
            memcpy(hash, bytes_hashes.items[i].hash, 32);
            return;
        }
    }
    if (bytes_hashes.count == bytes_hashes.cap) {
        bytes_hashes.cap = bytes_hashes.cap ? bytes_hashes.cap * 2 : 64;
        bytes_hashes.items = realloc(bytes_hashes.items, sizeof *bytes_hashes.items * (size_t)bytes_hashes.cap);
        if (!bytes_hashes.items) abort();
    }
    bytes_hash *h = &bytes_hashes.items[bytes_hashes.count++];
    h->bytes = bytes;
    h->size = size;
    purr_sha256_of(bytes, size, h->hash);
    memcpy(hash, h->hash, 32);
}

void asset_bytes_hash_forget(void)
{
    bytes_hashes.count = 0;
}

const uint8_t *asset_match_bytes(const asset_match *item, size_t *size)
{
    *size = item->size;
    if (item->data || !item->abs) return item->data;
    read_file *f = files_find(item->abs);
    if (!f || !file_bytes(f)) return NULL;
    *size = f->len;
    return f->data;
}

static bool is_utf8(const uint8_t *s, const size_t n)
{
    for (size_t i = 0; i < n;) {
        const uint8_t c = s[i];
        size_t more;
        uint32_t least;
        if (c < 0x80u) {
            i++;
            continue;
        } else if ((c & 0xE0u) == 0xC0u) {
            more = 1;
            least = 0x80u;
        } else if ((c & 0xF0u) == 0xE0u) {
            more = 2;
            least = 0x800u;
        } else if ((c & 0xF8u) == 0xF0u) {
            more = 3;
            least = 0x10000u;
        } else {
            return false;
        }
        if (i + more >= n) return false;
        uint32_t code = c & (0x3Fu >> more);
        for (size_t k = 1; k <= more; k++) {
            if (i + k >= n || (s[i + k] & 0xC0u) != 0x80u) return false;
            code = code << 6 | (s[i + k] & 0x3Fu);
        }
        if (code < least || code > 0x10FFFFu || (code >= 0xD800u && code <= 0xDFFFu)) return false;
        i += more + 1;
    }
    return true;
}

// ---------------------------------------------------------------------------
// URLs: fetched with curl, as purr fetches packages, and kept in the game's
// .purr/ by URL with the server's ETag, so a build asks whether the file
// changed and goes on from the cache when the server can't be reached. Each
// URL is asked about once in a process: at each build, and at each purr run's
// start.

typedef struct fetched {
    char *url;
    char *path; // The cache's file, or a temporary one; NULL when it couldn't be had
    char failed[256]; // Why, when it couldn't
} fetched;

static struct {
    fetched *items;
    int count, cap;
} fetches;

static void hex_of(const uint8_t hash[32], char out[65])
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[2 * i] = digits[hash[i] >> 4];
        out[2 * i + 1] = digits[hash[i] & 15];
    }
    out[64] = '\0';
}

// A line of `headers` (an HTTP response's) that starts with `name`, its value
// trimmed, into `out`.
static bool header_value(const char *headers, const char *name, char *out, const size_t size)
{
    const size_t n = strlen(name);
    for (const char *line = headers; *line; ) {
        const char *end = strchr(line, '\n');
        const size_t len = end ? (size_t)(end - line) : strlen(line);
        if (len > n && line[n] == ':') {
            bool same = true;
            for (size_t i = 0; i < n && same; i++) same = tolower((unsigned char)line[i]) == tolower((unsigned char)name[i]);
            if (same) {
                const char *v = line + n + 1;
                while (*v == ' ') v++;
                size_t vlen = (size_t)(line + len - v);
                while (vlen && (v[vlen - 1] == '\r' || v[vlen - 1] == ' ')) vlen--;
                if (vlen >= size) vlen = size - 1;
                memcpy(out, v, vlen);
                out[vlen] = '\0';
                return true;
            }
        }
        if (!end) break;
        line = end + 1;
    }
    return false;
}

// The status of the last response in `headers` (curl writes one block per
// response, redirects included): 0 for none.
static int last_status(const char *headers)
{
    int status = 0;
    for (const char *line = headers; *line; ) {
        if (strncmp(line, "HTTP/", 5) == 0) {
            const char *space = strchr(line, ' ');
            if (space) status = atoi(space + 1);
        }
        const char *end = strchr(line, '\n');
        if (!end) break;
        line = end + 1;
    }
    return status;
}

static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)(n > 0 ? n : 0) + 1);
    if (!text) abort();
    const size_t read = n > 0 ? fread(text, 1, (size_t)n, f) : 0;
    text[read] = '\0';
    fclose(f);
    return text;
}

static bool write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fputs(text, f);
    return fclose(f) == 0;
}

static bool safe_for_shell(const char *s)
{
    for (; *s; s++) {
        if (*s == '"' || *s == '\n' || *s == '\r' || *s == '%' || *s == '`' || *s == '$' || *s == '\\') return false;
    }
    return true;
}

// Whether an ETag can go in a header line: nothing in it ends the line or is
// no text. It's the server's, so it never goes on the command line, where a
// quote of it would end its argument (cmd.exe has no escape for one): curl
// reads it from a file.
static bool safe_etag(const char *s)
{
    for (; *s; s++) {
        if ((unsigned char)*s < 0x20 || *s == 0x7F) return false;
    }
    return true;
}

// Runs curl for `url`, into `out`, with the response's headers in `headers`:
// what curl said (its exit code), -1 when it couldn't run. `request`, if
// given, is a file of the request's own header lines (If-None-Match).
static int run_curl(const char *url, const char *out, const char *headers, const char *request)
{
    char command[4096];
    const int n = snprintf(command, sizeof command,
                           "curl -fsSL --retry 1 -m 60 -D \"%s\" -o \"%s\"%s%s%s \"%s\" 2>&1", headers, out,
                           request ? " -H \"@" : "", request ? request : "", request ? "\"" : "", url);
    if (n <= 0 || (size_t)n >= sizeof command) return -1;
    FILE *p = popen(command, "r");
    if (!p) return -1;
    char line[256];
    while (fgets(line, sizeof line, p)) { } // What it said goes unread: a failure is reported in Purr's own words
    const int code = pclose(p);
#ifdef _WIN32
    return code;
#else
    return code == -1 ? -1 : (code >> 8) & 0xFF;
#endif
}

static bool use_fetched;

void asset_files_use_fetched(const bool only)
{
    use_fetched = only;
    for (int i = 0; i < fetches.count; i++) {
        free(fetches.items[i].url);
        free(fetches.items[i].path);
    }
    fetches.count = 0; // Another game's folder, or its server again
}

// `url`'s bytes, fetched once in this process and kept in `game_folder`'s
// .purr/assets/urls/ by URL and ETag: the file they're in, or NULL with why.
static const fetched *fetch_url(const char *url, const char *game_folder)
{
    for (int i = 0; i < fetches.count; i++) {
        if (strcmp(fetches.items[i].url, url) == 0) return &fetches.items[i];
    }
    if (fetches.count == fetches.cap) {
        fetches.cap = fetches.cap ? fetches.cap * 2 : 8;
        fetches.items = realloc(fetches.items, sizeof *fetches.items * (size_t)fetches.cap);
        if (!fetches.items) abort();
    }
    fetched *f = &fetches.items[fetches.count++];
    memset(f, 0, sizeof *f);
    f->url = copy_cstr(url);
    if (!safe_for_shell(url)) {
        snprintf(f->failed, sizeof f->failed, "its address has a quote, a backslash or a dollar sign");
        return f;
    }
    // Where it's kept: by the URL's hash, with a .etag beside it
    uint8_t hash[32];
    purr_sha256_of(url, strlen(url), hash);
    char hex[65];
    hex_of(hash, hex);
    char dir[2048];
    if (game_folder) snprintf(dir, sizeof dir, "%s/.purr/assets/urls", game_folder);
    else snprintf(dir, sizeof dir, "%s/purr-assets", getenv("TMPDIR") ? getenv("TMPDIR") : getenv("TEMP") ? getenv("TEMP") : "/tmp");
    for (char *c = dir; *c; c++) { // Forward slashes, which every system and curl take, and the shell leaves alone
        if (*c == '\\') *c = '/';
    }
    if (!safe_for_shell(dir)) {
        snprintf(f->failed, sizeof f->failed, "the cache folder's path has a quote, a backslash or a dollar sign");
        return f;
    }
    folder_make(dir);
    char file[2200], etag_file[2200], headers_file[2200], fresh[2200], request_file[2200];
    snprintf(file, sizeof file, "%s/%s", dir, hex);
    snprintf(etag_file, sizeof etag_file, "%s/%s.etag", dir, hex);
    snprintf(headers_file, sizeof headers_file, "%s/%s.headers", dir, hex);
    snprintf(fresh, sizeof fresh, "%s/%s.new", dir, hex);
    snprintf(request_file, sizeof request_file, "%s/%s.request", dir, hex);
    const bool cached = folder_file_info(file, NULL, NULL);
    if (use_fetched) {
        if (cached) f->path = copy_cstr(file);
        else snprintf(f->failed, sizeof f->failed, "the game's source has no copy of it");
        return f;
    }
    char *etag = cached ? read_text(etag_file) : NULL;
    if (etag && !*etag) {
        free(etag);
        etag = NULL;
    }
    if (etag && !safe_etag(etag)) etag[0] = '\0';
    remove(headers_file);
    remove(fresh);
    remove(request_file);
    bool asks = false; // Whether the request says the ETag
    if (etag && *etag) {
        FILE *r = fopen(request_file, "wb");
        if (r) {
            fprintf(r, "If-None-Match: %s\n", etag);
            asks = fclose(r) == 0;
        }
    }
    const int code = run_curl(url, fresh, headers_file, asks ? request_file : NULL);
    remove(request_file);
    char *headers = read_text(headers_file);
    const int status = headers ? last_status(headers) : 0;
    remove(headers_file);
    if (code == 0 && status == 304 && cached) {
        remove(fresh); // Unchanged: what's cached stands
        f->path = copy_cstr(file);
    } else if (code == 0 && status >= 200 && status < 300 && folder_file_info(fresh, NULL, NULL)) {
        remove(file);
        if (rename(fresh, file) != 0) {
            snprintf(f->failed, sizeof f->failed, "it was downloaded, but can't be saved in %s", dir);
        } else {
            char tag[512] = "";
            if (headers) header_value(headers, "ETag", tag, sizeof tag);
            write_text(etag_file, tag);
            f->path = copy_cstr(file);
        }
    } else if (cached) {
        remove(fresh); // The server can't be reached: the cache stands, as an offline build does
        f->path = copy_cstr(file);
    } else {
        remove(fresh);
        if (code == -1) snprintf(f->failed, sizeof f->failed, "curl couldn't run");
        else if (status) snprintf(f->failed, sizeof f->failed, "the server answered %d", status);
        else snprintf(f->failed, sizeof f->failed, "the server can't be reached (curl exit code %d), and there's no "
                      "cached copy", code);
    }
    free(headers);
    free(etag);
    return f;
}

// ---------------------------------------------------------------------------
// Globs: `*` within a name, `**` across folders, `?` a character. Windows
// paths ignore case, as asset_path_same does.

static char fold(const char c)
{
#ifdef _WIN32
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
#else
    return c;
#endif
}

// Whether the pattern from `p` up to `p_end` matches the path from `s` up to
// `s_end`.
static bool glob_match(const char *p, const char *p_end, const char *s, const char *s_end)
{
    while (p < p_end) {
        if (p_end - p >= 2 && p[0] == '*' && p[1] == '*') {
            const char *rest = p + 2;
            while (rest < p_end && *rest == '/') rest++;
            for (const char *t = s;; t++) {
                if (glob_match(rest, p_end, t, s_end)) return true;
                if (t == s_end) return false;
            }
        }
        if (*p == '*') {
            for (const char *t = s;; t++) {
                if (glob_match(p + 1, p_end, t, s_end)) return true;
                if (t == s_end || *t == '/') return false;
            }
        }
        if (*p == '?') {
            if (s == s_end || *s == '/') return false;
        } else if (s == s_end || fold(*p) != fold(*s)) {
            return false;
        }
        p++;
        s++;
    }
    return s == s_end;
}

bool asset_glob_match(const char *p, const char *s)
{
    return glob_match(p, p + strlen(p), s, s + strlen(s));
}

// Whether the glob `p` could match a file in `folder` or under it, a path
// from where the glob starts that ends in '/': each of its folders' names has
// to match the pattern's part in its place, up to a part with a `**`, which
// matches at any depth. The pattern's last part is a file's name, so a
// pattern with no `**` reaches as many folders deep as it has slashes.
static bool glob_reaches(const char *p, const char *folder)
{
    while (*folder) {
        const char *part = p;
        for (; *p && *p != '/'; p++) {
            if (p[0] == '*' && p[1] == '*') return true;
        }
        if (!*p) return false;
        const char *name = folder;
        while (*folder != '/') folder++;
        if (!glob_match(part, p, name, folder)) return false;
        p++;
        folder++;
    }
    return true;
}

// The written path's fixed start, up to the folder the first wildcard is in:
// "art/run/*.png" -> "art/run/", "**/*.png" -> "".
static size_t fixed_prefix(const char *pattern)
{
    size_t last_slash = 0;
    for (size_t i = 0; pattern[i]; i++) {
        if (pattern[i] == '*' || pattern[i] == '?') return last_slash;
        if (pattern[i] == '/') last_slash = i + 1;
    }
    return last_slash;
}

typedef struct glob_walk {
    const char *base;    // The folder walked, absolute, ending in '/'
    const char *rest;    // The pattern from the base on
    const char *prefix;  // What the written path starts with, before the pattern's rest
    VEC(char *) keys;    // Each match as written from the declaring file
    VEC(char *) paths;   // ...and where it is
} glob_walk;

static void glob_found(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    glob_walk *w = user;
    const size_t base_len = strlen(w->base);
    if (strncmp(path, w->base, base_len) != 0) return;
    const char *relative = path + base_len;
    if (!asset_glob_match(w->rest, relative)) return;
    sb key = {0};
    sb_printf(&key, "%s%s", w->prefix, relative);
    vec_push(w->keys, key.data);
    vec_push(w->paths, str_to_cstr(str_from(path)));
}

// A glob's walk only goes where it could match: "*.png" in a game's own
// folder reads that folder's entries, and none of the folders under it.
static bool glob_enters(void *user, const char *folder)
{
    const glob_walk *w = user;
    const size_t base_len = strlen(w->base);
    return strncmp(folder, w->base, base_len) == 0 && glob_reaches(w->rest, folder + base_len);
}

static int key_order(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

// ---------------------------------------------------------------------------

// The path as written, with its escapes undone and backslashes as forward
// slashes. Arena.
const char *asset_written_path(const str text)
{
    char *out = arena_alloc((size_t)text.len + 1);
    int n = 0;
    for (int i = 0; i < text.len; i++) {
        char c = text.ptr[i];
        if (c == '\\' && i + 1 < text.len) {
            const char e = text.ptr[++i];
            c = e == 'n' ? '\n' : e == '\\' ? '/' : e;
        }
        out[n++] = c;
    }
    out[n] = '\0';
    return out;
}

static const char *kind_name(const asset_kind kind)
{
    return kind == ASSET_TEXT ? "string" : kind == ASSET_BYTES ? "List<byte>" : kind == ASSET_MESH ? "Mesh<...>"
         : kind == ASSET_SKINNED ? "SkinnedMesh<...>" : kind == ASSET_ANIMATIONS ? "AnimationCatalog"
         : kind == ASSET_ANIMATION ? "Animation" : kind == ASSET_HUMANOID ? "HumanoidRig"
         : "Grid2<Color>";
}

static bool source_extension(const char *path, const char *extension)
{
    size_t end = strlen(path);
    if (asset_path_is_url(path, end)) {
        const char *authority = strstr(path, "://") + 3;
        const char *part = authority + strcspn(authority, "/?#");
        if (*part != '/') return false;
        end = (size_t)(part - path) + strcspn(part, "?#");
    }
    const size_t length = strlen(extension);
    if (end < length) return false;
    for (size_t i = 0; i < length; i++) {
        const char ch = path[end - length + i];
        if ((ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch) != extension[i]) return false;
    }
    return true;
}

static bool asset_model_format_diagnostic(const char *path, const char *why, const loc at, const bool animations)
{
    // Called only after content inspection failed. A renamed glTF is still accepted.
    // Preserve errors from recognized model content, including unsupported features.
    if (!why || !strstr(why, "JSON") || strstr(why, "GLB") || strstr(why, "FBX")) return false;
    if (source_extension(path, ".gltf") || source_extension(path, ".glb") || source_extension(path, ".fbx")) return false;
    if (source_extension(path, ".obj")) {
        diag_error(at, "%s can't come from an OBJ file", animations ? "an AnimationCatalog" : "a SkinnedMesh");
        if (animations) diag_note("export the animations as glTF 2.0 or FBX");
        else diag_note("use Mesh<V> for a static OBJ, or export the model as glTF 2.0 or FBX");
    } else {
        diag_error(at, "'%s' isn't a supported %s format", path, animations ? "AnimationCatalog" : "SkinnedMesh");
        diag_note("export %s as glTF 2.0 (.gltf or .glb) or FBX (.fbx)", animations ? "the model's animations" :
                  "the rigged model");
    }
    return true;
}

bool asset_skinned_format_diagnostic(const char *path, const char *why, const loc at)
{
    return asset_model_format_diagnostic(path, why, at, false);
}

bool asset_animations_format_diagnostic(const char *path, const char *why, const loc at)
{
    return asset_model_format_diagnostic(path, why, at, true);
}

// A file a .gltf names beside it: read like any, and noted, so the mesh is
// read again when it changes. The files' list can move as one is read, so the
// .gltf's own entry is found again by its path afterwards.
typedef struct side_reader {
    const char *folder; // The .gltf's
    mesh_side *sides;
    int count;
} side_reader;

static const uint8_t *read_side(void *user, const char *path, size_t *size)
{
    side_reader *s = user;
    char *abs = asset_path_join(s->folder, path, strlen(path));
    const read_file *f = read_bytes_at(abs);
    s->sides = realloc(s->sides, sizeof *s->sides * (size_t)(s->count + 1));
    if (!s->sides) abort();
    s->sides[s->count++] = (mesh_side){abs, f ? f->size : 0, f ? f->modified : 0}; // One that's missing is noted too: it may come
    if (!f) return NULL;
    *size = f->len;
    return f->data;
}

static purr_skinned_keep_part_fn parts_keep;
static void *parts_user;
static uint8_t parts_key[32];

void asset_choose_parts(const purr_skinned_keep_part_fn keep, void *user, const str *patterns, const int count)
{
    parts_keep = keep;
    parts_user = user;
    purr_sha256 h;
    purr_sha256_init(&h);
    for (int i = 0; i < count; i++) {
        const uint32_t length = (uint32_t)patterns[i].len;
        purr_sha256_add(&h, &length, sizeof length);
        purr_sha256_add(&h, patterns[i].ptr, length);
    }
    purr_sha256_end(&h, parts_key);
}

static void clear_sides(side_reader *sides)
{
    for (int i = 0; i < sides->count; i++) free(sides->sides[i].path);
    free(sides->sides);
    sides->sides = NULL;
    sides->count = 0;
}

static bool check_cached_side(void *user, const char *path, const uint8_t hash[32])
{
    side_reader *sides = user;
    const read_file *f = read_at(path);
    if (!f || memcmp(f->hash, hash, 32)) return false;
    mesh_side *next = realloc(sides->sides, sizeof *next * (size_t)(sides->count + 1));
    if (!next) return false;
    sides->sides = next;
    sides->sides[sides->count++] = (mesh_side){copy_cstr(path), f->size, f->modified};
    return true;
}

static void import_cache_key_of(uint8_t cache[32], const read_file *f, const char *name, const char *kind, const uint8_t *chosen)
{
    purr_sha256 h;
    uint8_t variant[32];
    purr_sha256_init(&h);
    purr_sha256_add(&h, f->path, strlen(f->path) + 1);
    purr_sha256_add(&h, name, strlen(name) + 1); // Suffix-based format selection, including URLs.
    if (chosen) purr_sha256_add(&h, chosen, 32);
    purr_sha256_end(&h, variant);
    asset_cache_key(cache, kind, f->hash, variant, sizeof variant);
}

static void import_cache_key(uint8_t cache[32], const read_file *f, const char *name, const char *kind, const bool parts)
{
    import_cache_key_of(cache, f, name, kind, parts ? parts_key : NULL);
}


static void write_import_cache(const char *folder, const uint8_t key[32], const side_reader *sides,
                               const void *bytes, const size_t size)
{
    if (!folder) return;
    asset_cache_dependency *deps = calloc((size_t)sides->count + 1, sizeof *deps);
    if (!deps) return;
    bool ok = true;
    for (int i = 0; i < sides->count && ok; i++) {
        const read_file *f = read_at(sides->sides[i].path);
        ok = f != NULL;
        if (f) { deps[i].path = sides->sides[i].path; memcpy(deps[i].hash, f->hash, 32); }
    }
    if (ok) asset_import_cache_write(folder, key, deps, sides->count, bytes, size);
    free(deps);
}

bool asset_name_matches(const str pattern, const char *name, const uint32_t length)
{
    int p = 0, star = -1;
    uint32_t n = 0, resume = 0;
    while (n < length) {
        if (p < pattern.len && pattern.ptr[p] == '*') {
            star = p++;
            resume = n;
        } else if (p < pattern.len && pattern.ptr[p] == name[n]) {
            p++, n++;
        } else if (star >= 0) {
            p = star + 1;
            n = ++resume;
        } else return false;
    }
    while (p < pattern.len && pattern.ptr[p] == '*') p++;
    return p == pattern.len;
}

// Whether the files a mesh was read with are as they were then.
static bool sides_same(const read_file *f)
{
    for (int i = 0; i < f->side_count; i++) {
        unsigned long long size = 0, modified = 0;
        if (!folder_file_version(f->sides[i].path, &size, &modified)) size = modified = 0;
        if (size != f->sides[i].size || modified != f->sides[i].modified) return false;
    }
    return true;
}

// The portable model's geometry, in the same column layout the ordinary mesh
// pack writer takes. Skinning keeps these vertices in geometry-local space.
static mesh_file skin_geometry(const uint8_t *bytes, const uint32_t size)
{
    mesh_file m;
    if (!purr_mesh_data_of_model(bytes, size, &m)) abort(); // The decoder's own bytes, validated
    return m;
}

// Where a missing file might be: one with the same bytes, by the hashes the
// game's .purr/ keeps, or else files of that name, in the game's folder (or,
// with no game folder known, the declaring file's and those near it:
// candidate_enters). The peer tools say the same words, so editors attach
// their fixes to it.
typedef struct candidates {
    const char *name;
    const char *hex;
    unsigned long long size;
    VEC(char *) same_bytes;
    VEC(char *) same_name;
    size_t base; // With no game folder: the length of the folder the search starts in, which ends in '/'
    int folders; // ...and the folders it has looked in so far
} candidates;

// With no game folder, the search keeps near the declaring file (ASSET_NEAR_DEPTH, asset_files.h)
static bool candidate_enters(void *user, const char *folder)
{
    candidates *c = user;
    int depth = 0;
    for (const char *p = folder + c->base; *p; p++) depth += *p == '/';
    if (depth > ASSET_NEAR_DEPTH || c->folders >= ASSET_NEAR_FOLDERS) return false;
    c->folders++;
    return true;
}

static void candidate_found(void *user, const char *path, const unsigned long long size)
{
    candidates *c = user;
    if (c->hex && size == c->size) {
        const read_file *f = read_at(path);
        char hex[65];
        if (f) hex_of(f->hash, hex);
        if (f && strcmp(hex, c->hex) == 0) vec_push(c->same_bytes, str_to_cstr(str_from(path)));
    }
    if (asset_path_same(asset_path_name(path), c->name)) vec_push(c->same_name, str_to_cstr(str_from(path)));
}

static int candidate_order(const void *a, const void *b)
{
    return path_compare(*(char *const *)a, *(char *const *)b);
}

static void say_missing(const char *written, const char *abs, const char *folder, const char *game_folder, const loc at)
{
    diag_error(at, "no file at '%s' (%s)", written, abs);
    candidates c = {asset_path_name(abs), NULL, 0, {0}, {0}, strlen(folder), 1};
    asset_hashes known = {0};
    if (game_folder) {
        asset_hashes_load(&known, game_folder);
        char *from_game = asset_path_relative(game_folder, abs);
        const asset_hash *h = asset_hashes_find(&known, from_game);
        if (h) {
            c.hex = h->hex;
            c.size = h->size;
        }
        free(from_game);
    }
    char *root = NULL;
    if (game_folder) {
        root = malloc(strlen(game_folder) + 2);
        if (!root) abort();
        snprintf(root, strlen(game_folder) + 2, "%s/", game_folder);
    }
    if (root) folder_find_files(root, candidate_found, &c);
    else folder_find_files_in(folder, candidate_enters, candidate_found, &c);
    free(root);
    // By their paths, as the language server has them: a system lists a folder in whatever order it keeps it in
    if (c.same_bytes.count > 1) qsort(c.same_bytes.items, (size_t)c.same_bytes.count, sizeof(char *), candidate_order);
    if (c.same_name.count > 1) qsort(c.same_name.items, (size_t)c.same_name.count, sizeof(char *), candidate_order);
    if (c.same_bytes.count) {
        char *relative = asset_path_relative(folder, c.same_bytes.items[0]);
        diag_note("the same file is now at '%s'", relative);
        free(relative);
    } else if (c.same_name.count) {
        sb list = {0};
        for (int i = 0; i < c.same_name.count && i < 5; i++) {
            char *relative = asset_path_relative(folder, c.same_name.items[i]);
            sb_printf(&list, "%s'%s'", i ? ", " : "", relative);
            free(relative);
        }
        diag_note("files with that name: %s", list.data);
    }
    asset_hashes_free(&known);
}

// Reads `path`'s file as an item of `kind`; false, having said why, when it
// can't be read as one.
static bool read_item(asset_match *item, const char *key, const char *path, const asset_kind kind, const char *written, const loc at, const char *game_folder)
{
    read_file *f = read_at(path);
    // A Mesh whose import the cache has needs none of its file's bytes: any other kind reads them
    if (f && kind != ASSET_MESH && !file_bytes(f)) f = NULL;
    if (!f) {
        diag_error(at, "'%s' can't be read (%s)", written, path);
        return false;
    }
    item->key = key;
    item->abs = f->path;
    item->data = f->data;
    item->size = f->len;
    memcpy(item->hash, f->hash, 32);
    if (kind == ASSET_GRID) {
        if (!f->decoded) {
            f->decoded = true;
            image_file_read(f->data, f->len, key, &f->image, f->image_why);
        }
        if (!f->image.pixels) {
            diag_error(at, "'%s' can't be imported as an image: %s", key, f->image_why);
            diag_note("a %s asset can be PNG, RGB PSD, JPEG, TGA or BMP; for the raw bytes, use List<byte>",
                      kind_name(kind));
            return false;
        }
        item->image = f->image;
    } else if ((kind == ASSET_SKINNED || kind == ASSET_ANIMATIONS) && parts_keep) {
        // Some of its parts, for this declaration: decoded here, never into the file's cache, which has all of them
        char *folder = asset_path_folder(path);
        side_reader sides = {folder, NULL, 0};
        uint8_t *bytes = NULL, *fbx_glb = NULL;
        uint32_t size = 0;
        size_t fbx_glb_size = 0;
        char why[256], note[256];
        uint8_t cache[32];
        import_cache_key(cache, f, key, "skin-parts", true);
        size_t cached_size = 0;
        // Read ahead with the other declarations' (asset_files_parts_ahead): the entry this would read, checked
        mesh_file ahead_mesh;
        bool ahead = false;
        for (int i = 0; i < f->parts_ahead_count && !ahead; i++) {
            parts_read *r = &f->parts_ahead[i];
            if (memcmp(r->key, cache, sizeof cache) != 0) continue;
            if (r->old) asset_cache_mark_used(game_folder, cache);
            bytes = r->bytes;
            cached_size = r->size;
            ahead_mesh = r->mesh;
            ahead = true;
            *r = f->parts_ahead[--f->parts_ahead_count];
        }
        if (!ahead) bytes = asset_import_cache_read(game_folder, cache, check_cached_side, &sides, &cached_size);
        bool ok = ahead || (bytes && cached_size <= UINT32_MAX && purr_skinned_data_validate(bytes, cached_size));
        if (ok) size = (uint32_t)cached_size;
        else {
            free(bytes); bytes = NULL;
            clear_sides(&sides);
            f = read_bytes_at(path);
            if (!f) {
                clear_sides(&sides);
                free(folder);
                diag_error(at, "'%s' can't be read (%s)", written, path);
                return false;
            }
            const bool is_fbx = fbx_file_is(f->data, f->len, key);
            ok = !is_fbx || fbx_file_to_glb_parts(f->data, f->len, true, parts_keep, parts_user, &fbx_glb, &fbx_glb_size, why, note);
            // An FBX's parts were chosen as it was converted (its helpers' names are their parents'): its GLB keeps all of it
            if (ok) ok = purr_skinned_data_decode_parts(is_fbx ? fbx_glb : f->data, is_fbx ? fbx_glb_size : f->len, read_side, &sides,
                                                        is_fbx ? NULL : parts_keep, parts_user, &bytes, &size, why, note);

            if (ok) write_import_cache(game_folder, cache, &sides, bytes, size);
        }
        free(fbx_glb);
        free(folder);
        if (!ok) {
            for (int i = 0; i < sides.count; i++) free(sides.sides[i].path);
            free(sides.sides);
            if (!asset_skinned_format_diagnostic(key, why, at)) {
                diag_error(at, "'%s' %s", key, why);
                if (note[0]) diag_note("%s", note);
            }
            return false;
        }
        uint8_t *copy = arena_alloc(size ? size : 1u);
        memcpy(copy, bytes, size);
        item->skinned = copy;
        item->skinned_size = size;
        item->mesh = ahead ? ahead_mesh : skin_geometry(bytes, size); // Lives as the compiler does, as the arena's copy
        purr_skinned_data_free(bytes);
        item->side_count = sides.count;
        item->sides = arena_alloc(sizeof(char *) * (size_t)(sides.count ? sides.count : 1));
        for (int i = 0; i < sides.count; i++) {
            item->sides[i] = str_to_cstr(str_from(sides.sides[i].path));
            free(sides.sides[i].path);
        }
        free(sides.sides);
    } else if (kind == ASSET_SKINNED || kind == ASSET_ANIMATIONS || kind == ASSET_ANIMATION) {
        const read_file sides_check = {.sides = f->skin_sides, .side_count = f->skin_side_count};
        if (f->skin_tried && !sides_same(&sides_check)) forget_skin(f);
        if (!f->skin_tried && f->skin_ahead) { // Read ahead: its own, where it's the entry this would read
            uint8_t cache[32];
            import_cache_key(cache, f, key, "skin", false);
            if (memcmp(cache, f->skin_ahead_key, sizeof cache) != 0) forget_skin(f);
            else {
                if (f->skin_ahead_old) asset_cache_mark_used(game_folder, cache);
                f->skin_ahead = false;
                f->skin_tried = f->skin_ok = true;
                f->skin_why[0] = f->skin_note[0] = '\0';
            }
        }
        if (!f->skin_tried) {
            char *folder = asset_path_folder(path);
            side_reader sides = {folder, NULL, 0};
            uint8_t *bytes = NULL;
            uint32_t size = 0;
            char why[256], note[256];
            uint8_t *fbx_glb = NULL;
            size_t fbx_glb_size = 0;
            uint8_t cache[32];
            import_cache_key(cache, f, key, "skin", false);
            size_t cached_size;
            bytes = asset_import_cache_read(game_folder, cache, check_cached_side, &sides, &cached_size);
            bool ok = bytes && cached_size <= UINT32_MAX && purr_skinned_data_validate(bytes, cached_size);
            if (ok) size = (uint32_t)cached_size;
            else {
                free(bytes); bytes = NULL;
                clear_sides(&sides);
                f = read_bytes_at(path);
                if (!f) {
                    clear_sides(&sides);
                    free(folder);
                    diag_error(at, "'%s' can't be read (%s)", written, path);
                    return false;
                }
                const bool is_fbx = fbx_file_is(f->data, f->len, key);
                ok = !is_fbx || fbx_file_to_glb(f->data, f->len, true, &fbx_glb, &fbx_glb_size, why, note);
                if (ok) ok = purr_skinned_data_decode(is_fbx ? fbx_glb : f->data, is_fbx ? fbx_glb_size : f->len,
                    false, read_side, &sides, &bytes, &size, why, note);
                if (!ok && !is_fbx && source_extension(key, ".glb") &&
                    (f->len < 4 || memcmp(f->data, "glTF", 4) != 0) &&
                    strstr(why, "JSON")) {
                    snprintf(why, sizeof why, "has an invalid GLB header (expected glTF 2.0)");
                    snprintf(note, sizeof note, "re-export as glTF 2.0 binary (.glb), glTF JSON (.gltf) or FBX (.fbx)");
                }

                if (ok) write_import_cache(game_folder, cache, &sides, bytes, size);
            }
            if (ok) why[0] = note[0] = '\0';
            free(fbx_glb);
            free(folder);
            f = read_at(path);
            if (!f) {
                purr_skinned_data_free(bytes);
                for (int i = 0; i < sides.count; i++) free(sides.sides[i].path);
                free(sides.sides);
                diag_error(at, "'%s' can't be read (%s)", written, path);
                return false;
            }
            f->skin_tried = true;
            f->skin_ok = ok;
            f->skin = bytes;
            f->skin_size = size;
            f->skin_sides = sides.sides;
            f->skin_side_count = sides.count;
            memcpy(f->skin_why, why, sizeof why);
            memcpy(f->skin_note, note, sizeof note);
            if (ok) f->skin_mesh = skin_geometry(bytes, size);
        }
        if (!f->skin_ok) {
            if (!(kind == ASSET_ANIMATIONS || kind == ASSET_ANIMATION ? asset_animations_format_diagnostic(key, f->skin_why, at)
                                          : asset_skinned_format_diagnostic(key, f->skin_why, at))) {
                diag_error(at, "'%s' %s", key, f->skin_why);
                if (f->skin_note[0]) diag_note("%s", f->skin_note);
            }
            return false;
        }
        item->mesh = f->skin_mesh;
        item->skinned = f->skin;
        item->skinned_size = f->skin_size;
        item->side_count = f->skin_side_count;
        item->sides = arena_alloc(sizeof(char *) * (size_t)(f->skin_side_count ? f->skin_side_count : 1));
        for (int i = 0; i < f->skin_side_count; i++) item->sides[i] = str_to_cstr(str_from(f->skin_sides[i].path));
    } else if (kind == ASSET_MESH) {
        if (f->mesh_tried && !sides_same(f)) forget_mesh(f);
        if (!f->mesh_tried && f->mesh_ahead) { // Read ahead: its own, where it's the entry this would read
            uint8_t cache[32];
            import_cache_key(cache, f, key, "mesh", false);
            if (memcmp(cache, f->mesh_ahead_key, sizeof cache) != 0) forget_mesh(f);
            else {
                if (f->mesh_ahead_old) asset_cache_mark_used(game_folder, cache);
                f->mesh_ahead = false;
                f->mesh_tried = f->mesh_ok = true;
                f->mesh_why[0] = f->mesh_note[0] = '\0';
            }
        }
        if (!f->mesh_tried) {
            char *folder = asset_path_folder(path);
            side_reader sides = {folder, NULL, 0};
            mesh_file mesh = {0};
            char why[256], note[256];
            // What it is where its first bytes don't say is its name's to say: as written, as a fetched URL's file has another
            uint8_t cache[32];
            import_cache_key(cache, f, key, "mesh", false);
            size_t cached_size;
            uint8_t *cached = asset_import_cache_read(game_folder, cache, check_cached_side, &sides, &cached_size);
            bool ok = cached && asset_mesh_cache_decode(cached, cached_size, &mesh);
            free(cached);
            if (!ok) {
                clear_sides(&sides);
                f = read_bytes_at(path);
                if (!f) {
                    free(folder);
                    diag_error(at, "'%s' can't be read (%s)", written, path);
                    return false;
                }
                // What it is from here on: its bytes, where it was taken from the record
                item->data = f->data;
                item->size = f->len;
                memcpy(item->hash, f->hash, 32);
                ok = mesh_file_read(f->data, f->len, key, read_side, &sides, &mesh, why, note);
                if (ok && game_folder) {
                    size_t encoded_size;
                    uint8_t *encoded = asset_mesh_cache_encode(&mesh, &encoded_size);
                    if (encoded) write_import_cache(game_folder, cache, &sides, encoded, encoded_size);
                    free(encoded);
                }
            }
            if (ok) why[0] = note[0] = '\0';
            free(folder);
            f = read_at(path); // Where it is now: reading a file beside it may have moved the list
            if (!f) {
                diag_error(at, "'%s' can't be read (%s)", written, path);
                return false;
            }
            f->mesh_tried = true;
            f->mesh_ok = ok;
            f->mesh = mesh;
            f->sides = sides.sides;
            f->side_count = sides.count;
            memcpy(f->mesh_why, why, sizeof why);
            memcpy(f->mesh_note, note, sizeof note);
        }
        if (!f->mesh_ok) {
            diag_error(at, "'%s' %s", key, f->mesh_why);
            if (f->mesh_note[0]) diag_note("%s", f->mesh_note);
            return false;
        }
        item->mesh = f->mesh;
        item->side_count = f->side_count;
        item->sides = arena_alloc(sizeof(char *) * (size_t)(f->side_count ? f->side_count : 1));
        for (int i = 0; i < f->side_count; i++) item->sides[i] = str_to_cstr(str_from(f->sides[i].path));
    } else if (kind == ASSET_TEXT) {
        if (!f->utf8_known) {
            f->utf8_known = true;
            f->utf8 = is_utf8(f->data, f->len);
        }
        if (!f->utf8) {
            diag_error(at, "'%s' isn't UTF-8 text", key);
            diag_note("for the file's raw bytes, use List<byte>");
            return false;
        }
    }
    return true;
}

bool asset_mesh_tangents(asset_value *value, const loc at)
{
    if (!value || value->kind != ASSET_MESH || value->paths_only) return false;
    for (int i = 0; i < value->count; i++) {
        asset_match *item = &value->items[i];
        // Resolution already validated the file and its side buffers. Lookup
        // only: generating a variant never reimports or moves the file table.
        read_file *f = files_find(item->abs);
        if (!f || !f->mesh_ok) {
            diag_error(at, "can't compute tangents for '%s': its mesh wasn't loaded", item->key);
            return false;
        }
        if (!f->tangent_tried && f->tangent_ahead) { // Read ahead, of this mesh (model_one)
            if (f->tangent_ahead_old) asset_cache_mark_used(value->cache_folder, f->tangent_ahead_key);
            f->tangent_ahead = false;
            f->tangent_tried = f->tangent_ok = true;
            f->tangent_why[0] = f->tangent_note[0] = '\0';
        }
        if (!f->tangent_tried) {
            f->tangent_tried = true;
            uint8_t cache[32], source[32];
            size_t encoded_size = 0, cached_size;
            uint8_t *encoded = value->cache_folder ? asset_mesh_cache_encode(&f->mesh, &encoded_size) : NULL;
            uint8_t *cached = NULL;
            if (encoded) {
                purr_sha256_of(encoded, encoded_size, source);
                asset_cache_key(cache, "mesh-tangents", source, NULL, 0);
                cached = asset_cache_read(value->cache_folder, cache, &cached_size);
            }
            f->tangent_ok = cached && asset_mesh_cache_decode(cached, cached_size, &f->tangent_mesh);
            free(cached);
            if (!f->tangent_ok) {
                f->tangent_ok = mesh_file_with_tangents(&f->mesh, &f->tangent_mesh, f->tangent_why, f->tangent_note);
                if (f->tangent_ok && encoded) {
                    size_t size;
                    uint8_t *bytes = asset_mesh_cache_encode(&f->tangent_mesh, &size);
                    if (bytes) asset_cache_write(value->cache_folder, cache, bytes, size);
                    free(bytes);
                }
            }
            free(encoded);
        }
        if (!f->tangent_ok) {
            diag_error(at, "'%s' %s", item->key, f->tangent_why);
            if (f->tangent_note[0]) diag_note("%s", f->tangent_note);
            return false;
        }
        item->mesh = f->tangent_mesh;
    }
    return true;
}

// The declaring file's path, absolute: purrc is given paths as they were
// typed, which can be from where it runs.
static char *declaring_abs(const char *declaring)
{
    const bool absolute = declaring[0] == '/' || declaring[0] == '\\' || (declaring[0] && declaring[1] == ':');
    if (absolute) return copy_cstr(declaring);
    char cwd[4096];
    if (!folder_current(cwd, sizeof cwd)) return copy_cstr(declaring);
    char *abs = malloc(strlen(cwd) + strlen(declaring) + 2);
    if (!abs) abort();
    snprintf(abs, strlen(cwd) + strlen(declaring) + 2, "%s/%s", cwd, declaring);
    return abs;
}

static bool resolve_item(asset_match *item, const char *key, const char *absolute, const asset_kind kind,
                         const char *written, const loc at, const bool paths_only, const char *game_folder)
{
    if (!paths_only) return read_item(item, key, absolute, kind, written, at, game_folder);
    item->key = str_to_cstr(str_from(key));
    item->abs = absolute ? str_to_cstr(str_from(absolute)) : NULL;
    return true;
}

static asset_value *asset_resolve_impl(const char *declaring_as_given, const str path, const asset_kind kind,
                                      const bool many, const bool is_map, const loc at, const char *game_folder,
                                      const bool paths_only)
{
    const char *cache_folder = use_build_cache ? game_folder : NULL;
    char *declaring = declaring_abs(declaring_as_given);
    const char *written = asset_written_path(path);
    if (!*written) {
        diag_error(at, "an asset's path can't be empty: write one relative to this file, like \"art/hero.png\"");
        free(declaring);
        return NULL;
    }
    char *folder = asset_path_folder(declaring);
    free(declaring);
    asset_value *v = NEW(asset_value);
    v->kind = kind;
    v->cache_folder = cache_folder;
    v->many = many;
    v->is_map = is_map;
    v->paths_only = paths_only;
    const bool url = asset_path_is_url(written, strlen(written));
    const bool glob = !url && asset_path_is_glob(written, strlen(written));
    if (glob && !many) {
        diag_error(at, "'%s' can match many files, and this type holds one", written);
        diag_note("use 'List<%s>' or 'Map<string, %s>', or name one file", kind_name(kind), kind_name(kind));
        free(folder);
        return NULL;
    }
    // One file, or a URL, where the type holds many is a list or a map of that one, its key the path as written: a
    // declaration's path can go from a file to a glob and back with its type, and the code that reads it, as they are
    bool ok = true;
    if (url && paths_only) {
        v->items = arena_alloc(sizeof(asset_match));
        v->count = 1;
        resolve_item(&v->items[0], written, NULL, kind, written, at, true, cache_folder);
    } else if (url) {
        compile_progress("Importing asset", written, 0, 1);
        const fetched *f = fetch_url(written, game_folder);
        if (!f->path) {
            diag_error(at, "'%s' can't be fetched: %s", written, f->failed);
            diag_note("purrc downloads a URL once and keeps it in the game's .purr/ folder");
            ok = false;
        } else {
            v->items = arena_alloc(sizeof(asset_match));
            v->count = 1;
            ok = read_item(&v->items[0], written, f->path, kind, written, at, cache_folder);
            if (ok) compile_progress("Importing asset", written, 1, 1);
        }
    } else if (glob) {
        const size_t prefix_len = fixed_prefix(written);
        char *prefix = str_to_cstr((str){written, (int)prefix_len});
        char *base = asset_path_join(folder, prefix, prefix_len);
        const size_t base_len = strlen(base);
        char *base_slash = malloc(base_len + 2);
        if (!base_slash) abort();
        snprintf(base_slash, base_len + 2, "%s%s", base, base_len && base[base_len - 1] == '/' ? "" : "/");
        glob_walk w = {base_slash, written + prefix_len, prefix, {0}, {0}};
        folder_find_files_in(base_slash, glob_enters, glob_found, &w);
        if (w.keys.count == 0) {
            diag_error(at, "no file matches '%s'", written);
            diag_note("it searches from this file's folder, %s", folder);
            ok = false;
        } else {
            // In order of their paths' bytes, which is the order a List<T> has them and a map's keys are in
            char **pairs = malloc(sizeof(char *) * 2u * (size_t)w.keys.count);
            if (!pairs) abort();
            for (int i = 0; i < w.keys.count; i++) {
                pairs[2 * i] = w.keys.items[i];
                pairs[2 * i + 1] = w.paths.items[i];
            }
            qsort(pairs, (size_t)w.keys.count, sizeof(char *) * 2u, key_order);
            v->items = arena_alloc(sizeof(asset_match) * (size_t)w.keys.count);
            v->count = w.keys.count;
            for (int i = 0; i < w.keys.count && ok; i++) {
                if (!paths_only) compile_progress("Importing asset", pairs[2 * i + 1], i, w.keys.count);
                ok = resolve_item(&v->items[i], pairs[2 * i], pairs[2 * i + 1], kind, written, at, paths_only, cache_folder);
                if (!paths_only && ok) compile_progress("Importing asset", pairs[2 * i + 1], i + 1, w.keys.count);
            }
            free(pairs);
        }
        free(base_slash);
        free(base);
    } else {
        char *abs = asset_path_join(folder, written, strlen(written));
        if (!folder_file_info(abs, NULL, NULL)) {
            say_missing(written, abs, folder, game_folder, at);
            ok = false;
        } else {
            v->items = arena_alloc(sizeof(asset_match));
            v->count = 1;
            if (!paths_only) compile_progress("Importing asset", abs, 0, 1);
            ok = resolve_item(&v->items[0], written, abs, kind, written, at, paths_only, cache_folder);
            if (!paths_only && ok) compile_progress("Importing asset", abs, 1, 1);
        }
        free(abs);
    }
    free(folder);
    return ok ? v : NULL;
}

asset_value *asset_resolve(const char *declaring, const str path, const asset_kind kind, const bool many,
                           const bool is_map, const loc at, const char *game_folder)
{
    return asset_resolve_impl(declaring, path, kind, many, is_map, at, game_folder, false);
}

asset_value *asset_resolve_paths(const char *declaring, const str path, const asset_kind kind, const bool many,
                                 const bool is_map, const loc at, const char *game_folder)
{
    return asset_resolve_impl(declaring, path, kind, many, is_map, at, game_folder, true);
}

// A file whose name says it's an image, which read_item may decode
static bool named_as_image(const char *path)
{
    static const char *const suffixes[] = {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd"};
    const size_t n = strlen(path);
    for (size_t i = 0; i < sizeof suffixes / sizeof *suffixes; i++) {
        const size_t s = strlen(suffixes[i]);
        if (n < s) continue;
        bool same = true;
        for (size_t k = 0; k < s && same; k++) same = tolower((unsigned char)path[n - s + k]) == suffixes[i][k];
        if (same) return true;
    }
    return false;
}

typedef struct decode_ahead {
    read_file **files;
    const char **keys;
} decode_ahead;

static void decode_one(void *context, const uint32_t i)
{
    const decode_ahead *d = context;
    read_file *f = d->files[i];
    if (!file_bytes(f)) { // Taken from the record, and gone since: read_item says so
        snprintf(f->image_why, sizeof f->image_why, "its file can't be read");
        return;
    }
    image_file_read(f->data, f->len, d->keys[i], &f->image, f->image_why);
}

// Each image a decode holds as floats, and what decoding takes: a 4096-square one is hundreds of megabytes
enum { DECODES_AT_ONCE = 8 };

// The files to read at once, each into its entry of the files' table, which stays where it is meanwhile
typedef struct read_ahead {
    const int *entries; // Each one's place in the table
    char *const *paths;
    const unsigned long long *sizes, *modified;
} read_ahead;

static void read_one(void *context, const uint32_t i)
{
    const read_ahead *r = context;
    read_into(&files.items[r->entries[i]], r->paths[i], r->sizes[i], r->modified[i]); // One that can't be opened stays empty, for read_at to say
}

// A file whose name says it's a model, which read_item may read as a mesh or as a skinned model
static bool named_as_model(const char *path)
{
    static const char *const suffixes[] = {".glb", ".gltf", ".obj", ".fbx"};
    const size_t n = strlen(path);
    for (size_t i = 0; i < sizeof suffixes / sizeof *suffixes; i++) {
        const size_t s = strlen(suffixes[i]);
        if (n < s) continue;
        bool same = true;
        for (size_t k = 0; k < s && same; k++) same = tolower((unsigned char)path[n - s + k]) == suffixes[i][k];
        if (same) return true;
    }
    return false;
}

// The models whose imports are looked for in the cache at once, as read_item looks for one: an entry that names
// no file beside its own (a .gltf's with its buffers apart is read_item's to check), under the key a file is first
// named by. Each touches its own entry of the table alone.
typedef struct models_ahead {
    read_file **files;
    const char **keys;
    const char *game_folder;
} models_ahead;

static void model_one(void *context, const uint32_t i)
{
    const models_ahead *p = context;
    read_file *f = p->files[i];
    size_t size;
    import_cache_key(f->mesh_ahead_key, f, p->keys[i], "mesh", false);
    uint8_t *cached = asset_import_cache_read_alone(p->game_folder, f->mesh_ahead_key, &size, &f->mesh_ahead_old);
    f->mesh_ahead = cached && asset_mesh_cache_decode(cached, size, &f->mesh);
    free(cached);
    // The same mesh with tangents made for it, where a build before this one kept that (asset_mesh_tangents' key)
    size_t encoded_size;
    uint8_t *encoded = f->mesh_ahead ? asset_mesh_cache_encode(&f->mesh, &encoded_size) : NULL;
    if (encoded) {
        uint8_t source[32];
        purr_sha256_of(encoded, encoded_size, source);
        asset_cache_key(f->tangent_ahead_key, "mesh-tangents", source, NULL, 0);
        cached = asset_cache_read_unmarked(p->game_folder, f->tangent_ahead_key, &size, &f->tangent_ahead_old);
        f->tangent_ahead = cached && asset_mesh_cache_decode(cached, size, &f->tangent_mesh);
        free(cached);
        free(encoded);
    }
    import_cache_key(f->skin_ahead_key, f, p->keys[i], "skin", false);
    cached = asset_import_cache_read_alone(p->game_folder, f->skin_ahead_key, &size, &f->skin_ahead_old);
    if (cached && size <= UINT32_MAX && purr_skinned_data_validate(cached, size)) {
        f->skin = cached;
        f->skin_size = (uint32_t)size;
        f->skin_mesh = skin_geometry(cached, f->skin_size);
        f->skin_ahead = true;
    } else free(cached);
}

void asset_files_decode_ahead(const char *const *declaring, const str *paths, const int count, const char *game_folder)
{
    // The files the paths name, with each one's key, as asset_resolve finds them, where they are files on this
    // machine: every one is read ahead, the models among them looked for in the cache and the images decoded
    VEC(char *) keys = {0};
    VEC(char *) found = {0};
    VEC(bool) image = {0};
    for (int i = 0; i < count; i++) {
        const char *written = asset_written_path(paths[i]);
        if (!*written || asset_path_is_url(written, strlen(written))) continue;
        char *at = declaring_abs(declaring[i]);
        char *folder = asset_path_folder(at);
        free(at);
        if (asset_path_is_glob(written, strlen(written))) {
            const size_t prefix_len = fixed_prefix(written);
            char *prefix = str_to_cstr((str){written, (int)prefix_len});
            char *base = asset_path_join(folder, prefix, prefix_len);
            const size_t base_len = strlen(base);
            char *base_slash = malloc(base_len + 2);
            if (!base_slash) abort();
            snprintf(base_slash, base_len + 2, "%s%s", base, base_len && base[base_len - 1] == '/' ? "" : "/");
            glob_walk w = {base_slash, written + prefix_len, prefix, {0}, {0}};
            folder_find_files_in(base_slash, glob_enters, glob_found, &w);
            for (int k = 0; k < w.keys.count; k++) {
                vec_push(keys, w.keys.items[k]);
                vec_push(found, w.paths.items[k]);
                vec_push(image, named_as_image(w.paths.items[k]));
            }
            free(base_slash);
            free(base);
        } else {
            char *abs = asset_path_join(folder, written, strlen(written));
            if (folder_file_info(abs, NULL, NULL)) {
                vec_push(keys, str_to_cstr(str_from(written)));
                vec_push(found, str_to_cstr(str_from(abs)));
                vec_push(image, named_as_image(written));
            }
            free(abs);
        }
        free(folder);
    }
    // Read, on every processor: a big game's files are a gigabyte to read and hash. Each file not read yet gets its
    // entry first, here, as that may move the files' table; then the entries are filled at once. One the record
    // has as it is isn't read at all: what needs its bytes reads them (file_bytes).
    const size_t room = (size_t)(found.count ? found.count : 1);
    int *entries = arena_alloc(sizeof *entries * room);
    char **entry_paths = arena_alloc(sizeof *entry_paths * room);
    unsigned long long *sizes = arena_alloc(sizeof *sizes * room), *modified = arena_alloc(sizeof *modified * room);
    uint32_t unread = 0;
    for (int i = 0; i < found.count; i++) {
        bool listed = false; // A file two paths name is read once
        for (uint32_t k = 0; k < unread && !listed; k++) listed = asset_path_same(entry_paths[k], found.items[i]);
        if (listed || !folder_file_version(found.items[i], &sizes[unread], &modified[unread])) continue;
        bool read, told;
        read_file *f = file_entry(found.items[i], sizes[unread], modified[unread], &read, &told);
        if (read) continue;
        uint8_t hash[32];
        if (!told && file_known(found.items[i], sizes[unread], modified[unread], hash)) {
            take_known(f, sizes[unread], modified[unread], hash); // As recorded: nothing to read
            continue;
        }
        entries[unread] = (int)(f - files.items);
        entry_paths[unread++] = found.items[i];
    }
    read_ahead r = {entries, entry_paths, sizes, modified};
    build_threads_each(unread, 0u, read_one, &r);
    // The models' imports, each a file of the cache's: hundreds, a megabyte or so each
    models_ahead m = {arena_alloc(sizeof(read_file *) * room), arena_alloc(sizeof(char *) * room), game_folder};
    uint32_t models = 0;
    for (int i = 0; use_build_cache && game_folder && i < found.count; i++) {
        read_file *f = named_as_model(found.items[i]) ? file_had(found.items[i]) : NULL;
        if (!f || f->models_sought || f->mesh_tried || f->skin_tried) continue;
        f->models_sought = true;
        m.files[models] = f;
        m.keys[models++] = keys.items[i];
    }
    build_threads_each(models, 0u, model_one, &m);
    // Then what's to decode: what read_item would decode
    decode_ahead d = {arena_alloc(sizeof(read_file *) * room), arena_alloc(sizeof(char *) * room)};
    uint32_t n = 0;
    for (int i = 0; i < found.count; i++) {
        read_file *f = image.items[i] ? file_had(found.items[i]) : NULL;
        if (!f || f->decoded) continue;
        bool listed = false;
        for (uint32_t k = 0; k < n && !listed; k++) listed = d.files[k] == f;
        if (listed) continue;
        d.files[n] = f;
        d.keys[n] = keys.items[i];
        n++;
    }
    build_threads_each(n, DECODES_AT_ONCE, decode_one, &d);
    for (uint32_t i = 0; i < n; i++) d.files[i]->decoded = true;
}

typedef struct parts_seek {
    read_file *file;
    const char *game_folder;
    parts_read read;
    bool found;
} parts_seek;

static void parts_one(void *context, const uint32_t i)
{
    parts_seek *s = &((parts_seek *)context)[i];
    size_t size;
    uint8_t *bytes = asset_import_cache_read_alone(s->game_folder, s->read.key, &size, &s->read.old);
    if (bytes && size <= UINT32_MAX && purr_skinned_data_validate(bytes, size)) {
        s->read.bytes = bytes;
        s->read.size = (uint32_t)size;
        s->read.mesh = skin_geometry(bytes, s->read.size);
        s->found = true;
    } else free(bytes);
}

void asset_files_parts_ahead(const asset_parts_wanted *wanted, const int count, const char *game_folder)
{
    if (!use_build_cache || !game_folder || count <= 0) return;
    parts_seek *seeks = calloc((size_t)count, sizeof *seeks);
    if (!seeks) abort();
    uint32_t n = 0;
    for (int i = 0; i < count; i++) {
        const char *written = asset_written_path(wanted[i].path);
        const size_t len = strlen(written);
        if (!*written || asset_path_is_url(written, len) || asset_path_is_glob(written, len)) continue;
        char *at = declaring_abs(wanted[i].declaring);
        char *folder = asset_path_folder(at);
        char *abs = asset_path_join(folder, written, len);
        read_file *f = file_had(abs);
        free(abs);
        free(folder);
        free(at);
        if (!f) continue;
        // The key asset_choose_parts gives these patterns, and import_cache_key the file with it
        purr_sha256 h;
        uint8_t chosen[32];
        purr_sha256_init(&h);
        for (int k = 0; k < wanted[i].count; k++) {
            const uint32_t length = (uint32_t)wanted[i].patterns[k].len;
            purr_sha256_add(&h, &length, sizeof length);
            purr_sha256_add(&h, wanted[i].patterns[k].ptr, length);
        }
        purr_sha256_end(&h, chosen);
        parts_seek *s = &seeks[n];
        import_cache_key_of(s->read.key, f, written, "skin-parts", chosen);
        bool listed = false; // Two declarations of the same parts of a file read one entry
        for (uint32_t k = 0; k < n && !listed; k++) listed = seeks[k].file == f && !memcmp(seeks[k].read.key, s->read.key, 32);
        for (int k = 0; k < f->parts_ahead_count && !listed; k++) listed = !memcmp(f->parts_ahead[k].key, s->read.key, 32);
        if (listed) continue;
        s->file = f;
        s->game_folder = game_folder;
        n++;
    }
    build_threads_each(n, 0u, parts_one, seeks);
    for (uint32_t i = 0; i < n; i++) {
        if (!seeks[i].found) continue;
        read_file *f = seeks[i].file;
        f->parts_ahead = realloc(f->parts_ahead, sizeof *f->parts_ahead * (size_t)(f->parts_ahead_count + 1));
        if (!f->parts_ahead) abort();
        f->parts_ahead[f->parts_ahead_count++] = seeks[i].read;
    }
    free(seeks);
}

void asset_watched(const char *declaring_as_given, const str path, asset_path_fn found, void *user)
{
    const char *written = asset_written_path(path);
    if (!*written || asset_path_is_url(written, strlen(written))) return;
    char *declaring = declaring_abs(declaring_as_given);
    char *folder = asset_path_folder(declaring);
    free(declaring);
    if (asset_path_is_glob(written, strlen(written))) {
        const size_t prefix_len = fixed_prefix(written);
        char *base = asset_path_join(folder, written, prefix_len);
        sb with_slash = {0};
        sb_printf(&with_slash, "%s%s", base, base[0] && base[strlen(base) - 1] == '/' ? "" : "/");
        found(user, with_slash.data);
        free(base);
    } else {
        char *abs = asset_path_join(folder, written, strlen(written));
        found(user, abs);
        free(abs);
    }
    free(folder);
}

void asset_files_save_hashes(const char *game_folder, const asset_named *named, const int count)
{
    if (!game_folder) return;
    asset_hashes known = {0};
    asset_hashes now = {0};
    asset_hashes_load(&known, game_folder);
    for (int i = 0; i < count; i++) {
        const asset_named *n = &named[i];
        const char *written = asset_written_path(n->path);
        if (!*written || asset_path_is_url(written, strlen(written))) continue;
        if (n->value) {
            for (int k = 0; k < n->value->count; k++) {
                const asset_match *item = &n->value->items[k];
                char hex[65];
                for (int b = 0; b < 32; b++) snprintf(hex + b * 2, 3, "%02x", item->hash[b]);
                char *from_game = asset_path_relative(game_folder, item->abs);
                asset_hashes_set(&now, from_game, hex, item->size);
                free(from_game);
            }
        } else if (!asset_path_is_glob(written, strlen(written))) {
            // Missing, or unreadable: what was known of it stays, for finding it
            char *declaring = declaring_abs(n->declaring);
            char *folder = asset_path_folder(declaring);
            char *abs = asset_path_join(folder, written, strlen(written));
            char *from_game = asset_path_relative(game_folder, abs);
            asset_hashes_keep(&now, &known, from_game);
            free(from_game);
            free(abs);
            free(folder);
            free(declaring);
        }
    }
    asset_hashes_save(&now, game_folder);
    asset_hashes_free(&known);
    asset_hashes_free(&now);
}
