// Which lists, maps and classes are objects, and whose places keep them: see objects.h.
#include "objects.h"

#include "mentions.h"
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

bool object_stored(const program *prog, const type t)
{
    return prog->objects == OBJECTS_STORED || (prog->objects == OBJECTS_TYPES && type_stored(prog->stored_types, t));
}
