// Which lists, maps and classes are objects, and whose places keep them: see objects.h.
#include "objects.h"

#include "types.h"

#include <string.h>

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

int objects_values_at(const char *text, const size_t length)
{
    static const char is[] = "\n// plain code:";
    const size_t len = sizeof is - 1;
    for (size_t at = length; at > len; at--) {
        if (text[at - len - 1] != '\n' || memcmp(text + at - len - 1, is, len) != 0) continue;
        int line = 1;
        for (size_t i = 0; i < at - len; i++) line += text[i] == '\n';
        return line;
    }
    return 0;
}

bool objects_source(const program *prog, const source *src)
{
    if (prog->objects_said) return src && src->objects;
    return src && !src->package && strncmp(src->path, "<purr", 5) != 0;
}

bool objects_unit(const program *prog, const unit *u) { return u && !u->values && objects_source(prog, u->src); }

// What `names` are in the file `from`: `Row`, `Combat.Cell`, a generic struct, and `List<Row>`, C#'s events. A name with no
// namespace is the struct outside them all, where there is one, and not one that is nearer to the file
static void note_plain(const program *prog, const char *names, const unit *from)
{
    while (names && *names) {
        const char *end = strchr(names, ',');
        int len = end ? (int)(end - names) : (int)strlen(names);
        const bool list = len > 6 && memcmp(names, "List<", 5) == 0 && names[len - 1] == '>';
        const str name = list ? (str){names + 5, len - 6} : (str){names, len};
        decl *d = type_named(prog, NULL, name);
        if (!d) d = type_named(prog, from, name);
        if (d) *(list ? &d->plain_lists : &d->is_plain) = true;
        names = end ? end + 1 : NULL;
    }
}

void objects_plain(const program *prog)
{
    for (int i = 0; i < prog->units.count; i++) {
        const unit *file = prog->units.items[i];
        if (!file->outer && !file->values && file->src) note_plain(prog, file->src->plain, file);
    }
}

static const decl *as_written(const decl *d) { return d->generic_of ? d->generic_of : d; }

bool object_plain_list(const type t)
{
    const type of = t.kind == TY_LIST && t.decl ? t.decl->fields.items[0].type : (type){0};
    return of.kind == TY_STRUCT && of.decl && as_written(of.decl)->plain_lists;
}

bool object_plain(const type t) { return object_plain_list(t) || (t.kind == TY_STRUCT && t.decl && as_written(t.decl)->is_plain); }

bool object_class(const program *prog, const decl *d)
{
    d = as_written(d);
    return (d->kind == DECL_STRUCT || d->kind == DECL_GENERIC_STRUCT) && !d->builtin && !d->is_local && !d->is_shared
        && objects_unit(prog, d->unit) && !d->is_plain;
}
