#include "files.h"

#include <stdlib.h>
#include <string.h>

#include "purr/pack.h"

static void *must(void *p)
{
    if (!p) abort();
    return p;
}

text *text_of(const void *bytes, const size_t size)
{
    text *t = must(malloc(sizeof *t + size + 1));
    t->refs = 1;
    t->size = size;
    if (size) memcpy(t->bytes, bytes, size);
    t->bytes[size] = '\0';
    return t;
}

text *text_keep(text *t)
{
    t->refs++;
    return t;
}

void text_drop(text *t)
{
    if (t && !--t->refs) free(t);
}

bool same_text(const text *a, const text *b)
{
    return a == b || (a->size == b->size && memcmp(a->bytes, b->bytes, a->size) == 0);
}

// Where `name` is, or would be
static int place_of(const files *f, const char *name, bool *there)
{
    int from = 0, to = f->count;
    while (from < to) {
        const int at = (from + to) / 2, order = strcmp(f->items[at].name, name);
        if (order == 0) {
            *there = true;
            return at;
        }
        if (order < 0) from = at + 1;
        else to = at;
    }
    *there = false;
    return from;
}

file *find_file(const files *f, const char *name)
{
    bool there;
    const int at = place_of(f, name, &there);
    return there ? &f->items[at] : NULL;
}

void put_file(files *f, const char *name, text *is)
{
    bool there;
    const int at = place_of(f, name, &there);
    if (there) {
        text_drop(f->items[at].is);
        f->items[at].is = is;
        return;
    }
    if (f->count == f->room) {
        f->room = f->room ? f->room * 2 : 32;
        f->items = must(realloc(f->items, (size_t)f->room * sizeof *f->items));
    }
    memmove(f->items + at + 1, f->items + at, (size_t)(f->count - at) * sizeof *f->items);
    const size_t n = strlen(name) + 1;
    f->items[at] = (file){memcpy(must(malloc(n)), name, n), is};
    f->count++;
}

void drop_files(files *f)
{
    for (int i = 0; i < f->count; i++) {
        free(f->items[i].name);
        text_drop(f->items[i].is);
    }
    free(f->items);
    *f = (files){0};
}

files copy_files(const files *f)
{
    files out = {0};
    for (int i = 0; i < f->count; i++) put_file(&out, f->items[i].name, text_keep(f->items[i].is)); // Each goes last
    return out;
}

bool same_files(const files *a, const files *b)
{
    if (a->count != b->count) return false;
    for (int i = 0; i < a->count; i++)
        if (strcmp(a->items[i].name, b->items[i].name) != 0 || !same_text(a->items[i].is, b->items[i].is)) return false;
    return true;
}

uint8_t *pack_files(const files *f, size_t *size)
{
    size_t room = 0;
    for (int i = 0; i < f->count; i++) room += 8u + strlen(f->items[i].name) + f->items[i].is->size;
    uint8_t *whole = must(malloc(room + 1)), *at = whole;
    for (int i = 0; i < f->count; i++) {
        const file *one = &f->items[i];
        const uint32_t name = (uint32_t)strlen(one->name), bytes = (uint32_t)one->is->size;
        memcpy(at, &name, 4);
        memcpy(at + 4, one->name, name);
        memcpy(at + 4 + name, &bytes, 4);
        memcpy(at + 8 + name, one->is->bytes, bytes);
        at += 8u + name + bytes;
    }
    size_t packed_size = 0;
    uint8_t *packed = must(purr_pack_compress(whole, room, NULL, &packed_size));
    free(whole);
    uint8_t *out = must(malloc(packed_size + 8));
    memcpy(out, FILES_MAGIC, 8);
    memcpy(out + 8, packed, packed_size);
    free(packed);
    *size = packed_size + 8;
    return out;
}

static bool take(const uint8_t **at, size_t *left, const uint8_t **bytes, uint32_t *size)
{
    if (*left < 4) return false;
    memcpy(size, *at, 4);
    if (*size > *left - 4) return false;
    *bytes = *at + 4;
    *at += 4u + *size;
    *left -= 4u + *size;
    return true;
}

bool unpack_files(const uint8_t *bytes, const size_t size, const uint64_t most, files *out)
{
    *out = (files){0};
    purr_pack_compressed_header head;
    if (size < 8u + sizeof head || memcmp(bytes, FILES_MAGIC, 8) != 0) return false;
    memcpy(&head, bytes + 8, sizeof head);
    if (head.size > most) return false;
    size_t whole_size = 0;
    uint8_t *whole = purr_pack_expand(bytes + 8, size - 8u, &whole_size);
    if (!whole) return false;
    const uint8_t *at = whole, *name, *is;
    uint32_t name_size, is_size;
    size_t left = whole_size;
    bool ok = true;
    while (left && ok) {
        ok = take(&at, &left, &name, &name_size) && take(&at, &left, &is, &is_size) && name_size && !memchr(name, 0, name_size);
        if (!ok) break;
        char *named = must(malloc((size_t)name_size + 1));
        memcpy(named, name, name_size);
        named[name_size] = '\0';
        put_file(out, named, text_of(is, is_size));
        free(named);
    }
    free(whole);
    if (!ok) drop_files(out);
    return ok;
}
