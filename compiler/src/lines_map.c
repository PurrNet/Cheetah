#include "lines_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *lines_read_whole(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, len = 0;
    char *text = malloc(cap);
    for (size_t n; text && (n = fread(text + len, 1, cap - len - 1, f)) > 0;) {
        len += n;
        if (cap - len > 1) continue;
        char *grown = realloc(text, cap * 2);
        if (!grown) {
            free(text);
            text = NULL;
            break;
        }
        text = grown;
        cap *= 2;
    }
    fclose(f);
    if (text) text[len] = 0;
    return text;
}

static bool path_ends(const char *path, const char *end)
{
    const size_t n = strlen(path), m = strlen(end);
    return n >= m && memcmp(path + n - m, end, m) == 0;
}

// Whether `path` has the folders `inside` (written with '/') in it, by either slash
static bool path_has(const char *path, const char *inside)
{
    const size_t n = strlen(inside);
    for (const char *p = path; *p; p++) {
        size_t i = 0;
        while (i < n && p[i] && (p[i] == inside[i] || (inside[i] == '/' && p[i] == '\\'))) i++;
        if (i == n) return true;
    }
    return false;
}

static const char *const host_ids[DIAG_HOST_COUNT] = {
    [DIAG_HOST_PURR] = "purr", [DIAG_HOST_UNITY] = "unity", [DIAG_HOST_GODOT] = "godot",
    [DIAG_HOST_GODOT_CSHARP] = "godot-csharp", [DIAG_HOST_WEB] = "web", [DIAG_HOST_UNREAL] = "unreal",
};

const char *diag_host_id(const diag_host host)
{
    return host_ids[host >= 0 && host < DIAG_HOST_COUNT ? host : DIAG_HOST_PURR];
}

diag_host diag_host_named(const char *id)
{
    for (int h = 1; h < DIAG_HOST_COUNT; h++)
        if (strcmp(host_ids[h], id) == 0) return (diag_host)h;
    return DIAG_HOST_PURR;
}

diag_host lines_path_host(const char *path)
{
    static const struct {
        const char *end;
        diag_host host;
    } ends[] = {
        {".cs", DIAG_HOST_UNITY}, {".gd", DIAG_HOST_GODOT}, {".ts", DIAG_HOST_WEB}, {".tsx", DIAG_HOST_WEB}, {".mts", DIAG_HOST_WEB},
        {".h", DIAG_HOST_UNREAL}, {".cpp", DIAG_HOST_UNREAL}, {".inl", DIAG_HOST_UNREAL},
    };
    for (size_t i = 0; i < sizeof ends / sizeof ends[0]; i++)
        if (path_ends(path, ends[i].end)) return ends[i].host;
    return DIAG_HOST_PURR;
}

bool lines_path_packaged(const char *path, const diag_host host)
{
    switch (host) {
    case DIAG_HOST_UNITY: return path_has(path, "Library/PackageCache/") || path_has(path, "dev.purrnet.cheetah/");
    case DIAG_HOST_GODOT:
    case DIAG_HOST_GODOT_CSHARP: return strncmp(path, "addons/", 7) == 0 || path_has(path, "/addons/");
    default: return false;
    }
}

diag_host lines_map_host(const lines_map *map, const char *purr_path)
{
    if (map && map->host) return map->host;
    const bool godot = path_has(purr_path, ".godot/purr/");
    for (int i = 0; map && i < map->count; i++) {
        const diag_host host = lines_path_host(map->entries[i].from.file);
        if (host) return host == DIAG_HOST_UNITY && godot ? DIAG_HOST_GODOT_CSHARP : host;
    }
    if (path_has(purr_path, "Library/Purr/csharp/")) return DIAG_HOST_UNITY;
    if (path_has(purr_path, "node_modules/.purr/")) return DIAG_HOST_WEB;
    return godot ? DIAG_HOST_GODOT : DIAG_HOST_PURR;
}

static int entry_order(const void *a, const void *b)
{
    const lines_entry *x = a, *y = b;
    return (x->at > y->at) - (x->at < y->at);
}

static int name_order(const void *a, const void *b)
{
    const lines_name *x = a, *y = b;
    const int tail = strcmp(x->tail, y->tail);
    return tail ? tail : strcmp(x->purr, y->purr);
}

// One more of `*items`, whose room doubles: NULL out of memory
static void *grow(void *items, int *room, const int count, const size_t size)
{
    if (count < *room) return items;
    const int more = *room ? *room * 2 : 256;
    void *grown = realloc(items, (size_t)more * size);
    if (grown) *room = more;
    return grown;
}

lines_map *lines_map_read(const char *purr_path)
{
    return path_ends(purr_path, ".purr") ? lines_map_beside(purr_path) : NULL;
}

lines_map *lines_map_beside(const char *purr_path)
{
    const size_t n = strlen(purr_path);
    char *name = malloc(n + 5);
    if (!name) return NULL;
    memcpy(name, purr_path, n);
    memcpy(name + n, ".map", 5);
    char *text = lines_read_whole(name);
    free(name);
    if (!text) return NULL;
    lines_map *map = calloc(1, sizeof *map);
    if (!map) {
        free(text);
        return NULL;
    }
    map->text = text;
    int entry_room = 0, name_room = 0;
    for (char *line = text; line && *line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cr = strchr(line, '\r');
        if (cr) *cr = 0;
        char *parts[7];
        int count = 0;
        for (char *p = line; p && count < 7;) {
            parts[count++] = p;
            p = strchr(p, '\t');
            if (p) *p++ = 0;
        }
        line = next;
        if (strcmp(parts[0], "host") == 0) { // host \t id
            if (count == 2) map->host = diag_host_named(parts[1]);
        } else if (strcmp(parts[0], "name") == 0) { // name \t the Purr's \t the developer's [\t path \t line \t column]
            if ((count != 3 && count != 6) || !parts[1][0] || !parts[2][0]) continue;
            lines_name *grown = grow(map->names, &name_room, map->name_count, sizeof *grown);
            if (!grown) break;
            map->names = grown;
            const char *dot = strrchr(parts[1], '.');
            grown[map->name_count++] = (lines_name){
                parts[1], parts[2], dot ? dot + 1 : parts[1],
                count == 6 ? (lines_place){parts[3], atoi(parts[4]), atoi(parts[5])} : (lines_place){"", 0, 0}};
        } else if (count == 4) { // the Purr's line \t path \t line \t column
            lines_entry *grown = grow(map->entries, &entry_room, map->count, sizeof *grown);
            if (!grown) break;
            map->entries = grown;
            grown[map->count++] = (lines_entry){atoi(parts[0]), {parts[1], atoi(parts[2]), atoi(parts[3])}};
        }
    }
    if (map->count) qsort(map->entries, (size_t)map->count, sizeof *map->entries, entry_order);
    if (map->name_count) qsort(map->names, (size_t)map->name_count, sizeof *map->names, name_order);
    // The project's folder: the one Library/Purr/csharp/ is in
    size_t length = 0;
    for (const char *p = purr_path; *p; p++) {
        if ((p == purr_path || p[-1] == '/' || p[-1] == '\\') && (strncmp(p, "Library/Purr/csharp/", 20) == 0 ||
                                                                  strncmp(p, "Library\\Purr\\csharp\\", 20) == 0))
            length = (size_t)(p - purr_path), map->in_project = true;
    }
    map->project = malloc(length + 1);
    if (!map->project || (!map->count && !map->name_count && !map->host)) {
        lines_map_free(map);
        return NULL;
    }
    memcpy(map->project, purr_path, length);
    map->project[length] = 0;
    return map;
}

void lines_map_free(lines_map *map)
{
    if (!map) return;
    free(map->text);
    free(map->entries);
    free(map->names);
    free(map->project);
    free(map);
}

// The last entry at or before the number, NULL where that names no file
static const lines_entry *entry_to(const lines_map *map, const int number)
{
    int low = 0, high = map ? map->count : 0; // The first entry past it
    while (low < high) {
        const int middle = (low + high) / 2;
        if (map->entries[middle].at <= number) low = middle + 1;
        else high = middle;
    }
    return low == 0 || !map->entries[low - 1].from.file[0] ? NULL : &map->entries[low - 1];
}

const lines_place *lines_map_at(const lines_map *map, const int line)
{
    const lines_entry *e = entry_to(map, line);
    return e ? &e->from : NULL;
}

const lines_place *lines_map_numbered(const lines_map *map, const int number)
{
    const lines_entry *e = entry_to(map, number);
    return e && e->at == number ? &e->from : NULL;
}

const lines_name *lines_map_name(const lines_map *map, const str purr, const char **host)
{
    if (!map || purr.len <= 0) return NULL;
    str tail = purr;
    for (int i = 0; i < purr.len; i++) {
        if (purr.ptr[i] == '.') tail = (str){purr.ptr + i + 1, purr.len - i - 1};
    }
    int low = 0, high = map->name_count; // The first of the tail's
    while (low < high) {
        const int middle = (low + high) / 2;
        const char *its = map->names[middle].tail;
        const int order = strncmp(its, tail.ptr, (size_t)tail.len);
        if (order < 0) low = middle + 1;
        else high = middle;
    }
    const lines_name *alone = NULL;
    int with = 0;
    for (; low < map->name_count && str_eq_c(tail, map->names[low].tail); low++) {
        const lines_name *name = &map->names[low];
        if (str_eq_c(purr, name->purr)) {
            if (host) *host = name->host;
            return name;
        }
        alone = name;
        with++;
    }
    if (with != 1 || tail.len != purr.len) return NULL;
    const size_t space = (size_t)(alone->tail - alone->purr);
    if (host) *host = strncmp(alone->purr, alone->host, space) == 0 ? alone->host + space : alone->host;
    return alone;
}

char *lines_map_path(const lines_map *map, const lines_place *at)
{
    const bool rooted = at->file[0] == '/' || at->file[0] == '\\' || (at->file[0] && at->file[1] == ':');
    const size_t n = rooted ? 0 : strlen(map->project), m = strlen(at->file);
    char *path = malloc(n + m + 1);
    if (!path) return NULL;
    memcpy(path, map->project, n);
    memcpy(path + n, at->file, m + 1);
    return path;
}
