// .purrbake files: content authored in an engine's editor, read as the Purr it stands for (bake.h).

#include "bake.h"
#include "say.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// The kinds of content a file can hold, each by its key, and the namespace of the package its Purr is written with
static const struct {
    const char *key, *package;
    void (*read)(baker *b, const graph_json *is);
} bake_kinds[] = {
    {"animators", "Animator", bake_animators},
    {"navmeshes", "Navigation", bake_navmeshes},
};
enum { BAKE_KINDS = sizeof bake_kinds / sizeof bake_kinds[0] };

bool bake_is_path(const char *path)
{
    const size_t n = strlen(path);
    return n >= 9 && strcmp(path + n - 9, ".purrbake") == 0;
}

bool bake_is_with(const char *json, const char *package)
{
    for (int i = 0; i < BAKE_KINDS; i++) {
        if (strcmp(bake_kinds[i].package, package) != 0) continue;
        const size_t n = strlen(bake_kinds[i].key);
        for (const char *p = json; (p = strstr(p, bake_kinds[i].key)); p += n) {
            if (p > json && p[-1] == '"' && p[n] == '"' && p[n + 1 + strspn(p + n + 1, " \t\r\n")] == ':') return true;
        }
    }
    return false;
}

void bake_fault(baker *b, const graph_json *at, const char *fmt, ...)
{
    char said[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(said, sizeof said, fmt, args);
    va_end(args);
    diag_error_rule(at ? at->at : (loc){0}, "%s", said);
    b->failed = true;
}

// ---------------------------------------------------------------------------
// Where a message is said

loc bake_place(baker *b, const graph_json *object)
{
    const loc own = object ? object->at : (loc){0};
    const graph_json *at = graph_json_get(object, "at");
    if (!b->placed || !at || at->kind != GJ_NUMBER) return own;
    if (!b->map) b->map = lines_map_beside(b->path); // For its first message
    const lines_place *is = lines_map_numbered(b->map, (int)at->number);
    if (!is) return own;
    const char *name = str_to_cstr(str_from(is->file));
    const loc place = {is->line > 0 ? is->line : 1, is->col > 0 ? is->col : 1, 0};
    for (int i = 0; i < b->places.count; i++) {
        if (strcmp(b->places.items[i]->path, name) == 0) return (loc){place.line, place.col, b->places.items[i]->file};
    }
    source *src = NEW(source);
    src->path = name;
    // Its text is for the line under the message: a scene has none to show
    src->text = is->line > 0 ? graph_read_file(name, &src->len) : NULL;
    if (!src->text) {
        src->text = "";
        src->len = 0;
    }
    diag_add_source(src);
    vec_push(b->places, src);
    return (loc){place.line, place.col, src->file};
}

// ---------------------------------------------------------------------------
// Names

static int folded(const char c, const bool folds)
{
    return folds && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : (unsigned char)c;
}

int bake_name_hash(const str name, const bool folds)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (int i = 0; i < name.len; i++) {
        crc ^= (uint32_t)folded(name.ptr[i], folds);
        for (int k = 0; k < 8; k++) crc = crc & 1u ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    crc = ~crc;
    return crc <= 0x7FFFFFFFu ? (int)crc : (int)(crc - 0x80000000u) + (-2147483647 - 1);
}

bool bake_name_is(const str a, const str b, const bool folds)
{
    if (a.len != b.len) return false;
    for (int i = 0; i < a.len; i++) {
        if (folded(a.ptr[i], folds) != folded(b.ptr[i], folds)) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// The file's fields

str bake_text(baker *b, const graph_json *object, const char *key, const char *fallback)
{
    const graph_json *is = graph_json_get(object, key);
    if (is && is->kind == GJ_STRING) return is->text;
    if (is && is->kind != GJ_NULL) bake_fault(b, is, "'%s' must be text", key);
    return str_from(fallback);
}

bool bake_flag(baker *b, const graph_json *object, const char *key, const bool fallback)
{
    const graph_json *is = graph_json_get(object, key);
    if (is && is->kind == GJ_BOOL) return is->boolean;
    if (is) bake_fault(b, is, "'%s' must be true or false", key);
    return fallback;
}

double bake_number(baker *b, const graph_json *object, const char *key, const double fallback)
{
    const graph_json *is = graph_json_get(object, key);
    if (is && is->kind == GJ_NUMBER) return is->number;
    if (is) bake_fault(b, is, "'%s' must be a number", key);
    return fallback;
}

const graph_json *bake_list(baker *b, const graph_json *object, const char *key)
{
    const graph_json *is = graph_json_get(object, key);
    if (is && is->kind != GJ_ARRAY) {
        bake_fault(b, is, "'%s' must be a list", key);
        return NULL;
    }
    return is;
}

void bake_known(baker *b, const graph_json *object, const char *what, const char *known)
{
    if (!object || object->kind != GJ_OBJECT) {
        bake_fault(b, object, "%s must be an object", what);
        return;
    }
    for (int i = 0; i < object->count; i++) {
        const str key = object->keys[i];
        bool found = false;
        for (const char *p = known; *p && !found;) {
            const size_t n = strcspn(p, " ");
            found = (size_t)key.len == n && memcmp(key.ptr, p, n) == 0;
            p += n;
            while (*p == ' ') p++;
        }
        if (!found) bake_fault(b, object->items[i], "%s has no '" STR_FMT "'. It has: %s", what, STR_ARG(key), known);
    }
}

// ---------------------------------------------------------------------------
// Purr's text

void bake_put_float(sb *out, const double value)
{
    const float is = (float)value;
    if (isfinite(is) && is != 0) sb_printf(out, "%.9g", (double)is);
    else sb_put(out, "0");
}

void bake_put_int(sb *out, const int value)
{
    if (value == -2147483647 - 1) sb_put(out, "(-2147483647 - 1)"); // Its digits alone are past an int's
    else sb_printf(out, "%d", value);
}

void bake_put_string(sb *out, const str text)
{
    sb_put(out, "\"");
    for (int i = 0; i < text.len; i++) {
        const char c = text.ptr[i];
        switch (c) {
        case '"': sb_put(out, "\\\""); break;
        case '\\': sb_put(out, "\\\\"); break;
        case '\n': sb_put(out, "\\n"); break;
        case '\r': sb_put(out, "\\r"); break;
        case '\t': sb_put(out, "\\t"); break;
        default: sb_putn(out, (unsigned char)c < ' ' ? " " : &c, 1); break;
        }
    }
    sb_put(out, "\"");
}

// ---------------------------------------------------------------------------
// A file

bool bake_lower(source *src, const bool placed)
{
    const graph_json *root = graph_json_parse(src);
    if (!root) return false;
    baker b = {.path = src->path, .host = DIAG_HOST_PURR, .placed = placed};
    const graph_json *version = graph_json_get(root, "purrbake");
    if (root->kind != GJ_OBJECT || !version || version->kind != GJ_NUMBER) {
        bake_fault(&b, root, "an authored content file must start with its format version: '{ \"purrbake\": 1, ... }'");
        return false;
    }
    if (version->number != 1) {
        bake_fault(&b, version, "this file uses format version %g, and this purr reads version 1. Use the purr that came "
                                "with what wrote it, and build again", version->number);
        return false;
    }
    const str host = bake_text(&b, root, "host", "");
    if (host.len) {
        b.host = diag_host_named(str_to_cstr(host));
        if (b.host == DIAG_HOST_PURR)
            bake_fault(&b, graph_json_get(root, "host"), "'" STR_FMT "' is none of the front ends in "
                       "frontends/registry.json", STR_ARG(host));
    }
    for (int i = 0; i < root->count; i++) {
        const str key = root->keys[i];
        if (str_eq_c(key, "purrbake") || str_eq_c(key, "host")) continue;
        int kind = 0;
        while (kind < BAKE_KINDS && !str_eq_c(key, bake_kinds[kind].key)) kind++;
        if (kind < BAKE_KINDS) bake_kinds[kind].read(&b, root->items[i]);
        else bake_fault(&b, root->items[i], "purr bakes no content called '" STR_FMT "'", STR_ARG(key));
    }
    lines_map_free(b.map);
    if (b.failed) return false;
    src->text = b.out.data ? b.out.data : "";
    src->len = b.out.len;
    src->authored = false; // Nobody wrote this Purr
    return true;
}

bool bake_text_of(const char *path, sb *out)
{
    source *src = NEW(source);
    src->path = path;
    src->text = graph_read_file(path, &src->len);
    if (!src->text) {
        say_error("can't read '%s'; check that it exists and is readable", path);
        return false;
    }
    diag_add_source(src);
    if (!bake_lower(src, true)) return false;
    sb_putn(out, src->text, src->len);
    return true;
}
