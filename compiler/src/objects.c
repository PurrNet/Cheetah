// Which written places keep objects that are in two places at once: see objects.h.
#include "objects.h"

#include "say.h"
#include "types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int mark_order(const void *a, const void *b)
{
    const object_mark *x = a, *y = b;
    if (x->line != y->line) return x->line < y->line ? -1 : 1;
    if (x->col != y->col) return x->col < y->col ? -1 : 1;
    const int path = strcmp(x->path, y->path);
    return path ? path : x->part < y->part ? -1 : x->part > y->part;
}

const char *objects_said(const char *text, size_t *length)
{
    static const char says[] = "// plain values:";
    size_t len = *length;
    while (len && (text[len - 1] == '\n' || text[len - 1] == '\r' || text[len - 1] == ' ')) len--;
    size_t at = len;
    while (at && text[at - 1] != '\n') at--;
    if (len - at < sizeof says - 1 || memcmp(text + at, says, sizeof says - 1) != 0) return NULL;
    *length = at;
    at += sizeof says - 1;
    while (at < len && text[at] == ' ') at++;
    char *names = arena_alloc(len - at + 1);
    memcpy(names, text + at, len - at);
    names[len - at] = '\0';
    return names;
}

bool objects_source(const program *prog, const source *src)
{
    if (prog->objects_said) return src && src->objects;
    return src && !src->package && strncmp(src->path, "<purr", 5) != 0;
}

bool objects_unit(const program *prog, const unit *u) { return u && objects_source(prog, u->src); }

// Whether the type `name` is a plain value in the language it was written in: C#'s structs and tuples, which its front
// end lists (`// plain values: Row,Cell`)
static bool plain_value(const program *prog, const str name)
{
    for (const char *at = prog->plain_values; at && *at;) {
        const char *end = strchr(at, ',');
        const int len = end ? (int)(end - at) : (int)strlen(at);
        if (len == name.len && memcmp(at, name.ptr, (size_t)len) == 0) return true;
        at = end ? end + 1 : NULL;
    }
    return false;
}

bool object_plain_list(const program *prog, const type t)
{
    if (t.kind != TY_LIST || !prog->plain_values || !strchr(prog->plain_values, '<')) return false;
    return plain_value(prog, str_from(type_name(t)));
}

bool object_class(const program *prog, const decl *d)
{
    if (d->generic_of) d = d->generic_of;
    return (d->kind == DECL_STRUCT || d->kind == DECL_GENERIC_STRUCT) && !d->builtin && !d->is_local && !d->is_shared
        && objects_unit(prog, d->unit) && !plain_value(prog, d->name);
}

void object_marks_sort(object_marks *marks)
{
    if (marks->places.count) qsort(marks->places.items, (size_t)marks->places.count, sizeof *marks->places.items, mark_order);
}

bool object_marked(const object_marks *marks, const loc at, const int part, int *kind)
{
    if (!marks->places.count || !at.line) return false;
    const object_mark one = {diag_source(at.file)->path, at.line, at.col, part, 0};
    const object_mark *found = bsearch(&one, marks->places.items, (size_t)marks->places.count, sizeof one, mark_order);
    if (found) *kind = found->kind;
    return found != NULL;
}

bool object_part_marked(const object_marks *marks, const loc at)
{
    if (!marks->places.count || !at.line) return false;
    const object_mark one = {diag_source(at.file)->path, at.line, at.col, 1, 0};
    int from = 0, to = marks->places.count; // The first that isn't before it
    while (from < to) {
        const int mid = (from + to) / 2;
        if (mark_order(&marks->places.items[mid], &one) < 0) from = mid + 1;
        else to = mid;
    }
    if (from == marks->places.count) return false;
    const object_mark *next = &marks->places.items[from];
    return next->line == at.line && next->col == at.col && strcmp(next->path, one.path) == 0;
}

void object_marks_write(const object_marks *marks, const char *path)
{
    FILE *f = strcmp(path, "-") == 0 ? stdout : fopen(path, "wb");
    if (!f) {
        say_error("can't write '%s'", path);
        return;
    }
    for (int i = 0; marks && i < marks->places.count; i++) {
        const object_mark *m = &marks->places.items[i];
        fprintf(f, "%s\t%d\t%d\t%d", m->path, m->line, m->col, m->kind);
        fprintf(f, m->part ? "\t%d\n" : "\n", m->part);
    }
    if (f != stdout) fclose(f);
}

object_marks *object_marks_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        say_error("can't read '%s', the list of places that keep objects", path);
        return NULL;
    }
    object_marks *marks = NEW(object_marks);
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "type\t", 5) == 0) {
            vec_push(marks->types, str_to_cstr(str_from(line + 5)));
            continue;
        }
        char *tab = strchr(line, '\t');
        object_mark one = {0};
        if (!tab || sscanf(tab, "%d%d%d%d", &one.line, &one.col, &one.kind, &one.part) < 3) continue;
        *tab = '\0';
        one.path = str_to_cstr(str_from(line));
        vec_push(marks->places, one);
    }
    fclose(f);
    object_marks_sort(marks);
    return marks;
}
