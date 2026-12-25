// A zip in memory (unpack.h), each file given whole. An archive over 4 GB or of over 65,535 files lists them another way,
// and purr's never is one.

#include "unpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unzip.h"

static uint32_t get16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | get16(p + 2) << 16;
}

typedef struct entry {
    char name[1024];
    uint32_t method, packed, whole, local, mode;
} entry;

static bool read_entry(const uint8_t *zip, const uint64_t size, uint64_t *at, entry *e)
{
    const uint8_t *p = zip + *at;
    if (size - *at < 46 || get32(p) != 0x02014b50u) return false;
    const uint32_t name = get16(p + 28), rest = get16(p + 30) + get16(p + 32);
    if (size - *at - 46 < (uint64_t)name + rest || name >= sizeof e->name || memchr(p + 46, '\0', name)) return false;
    memcpy(e->name, p + 46, name);
    e->name[name] = '\0';
    for (char *c = e->name; *c; c++)
        if (*c == '\\') *c = '/';
    e->method = get16(p + 10);
    e->packed = get32(p + 20);
    e->whole = get32(p + 24);
    e->local = get32(p + 42);
    e->mode = get16(p + 4) >> 8 == 3 ? get32(p + 38) >> 16 : 0;
    *at += 46 + (uint64_t)name + rest;
    return true;
}

static purr_unpack_end broken(char *why, const size_t capacity, const char *how, const char *name)
{
    snprintf(why, capacity, "%s%s", how, name);
    return PURR_UNPACK_BROKEN;
}

purr_unpack_end purr_unpack(const uint8_t *zip, const uint64_t size, const purr_unpack_file each, void *user, char *why,
                            const size_t capacity)
{
    // The end record is last, but for a comment
    uint64_t end = size >= 22 ? size - 22 : 0;
    while (end > 0 && size - end < 22 + 65535 && get32(zip + end) != 0x06054b50u) end--;
    if (size < 22 || get32(zip + end) != 0x06054b50u) return broken(why, capacity, "it isn't a zip archive", "");
    const uint32_t count = get16(zip + end + 10);
    const uint64_t start = get32(zip + end + 16);
    entry e;
    // Every name first, so an archive with a bad one leaves nothing behind
    for (int pass = 0; pass < 2; pass++) {
        uint64_t at = start;
        for (uint32_t i = 0; i < count; i++) {
            if (at > size || !read_entry(zip, size, &at, &e)) return broken(why, capacity, "its list of files is broken", "");
            if (pass == 0) {
                if (unzip_stays(e.name)) continue;
                snprintf(why, capacity, "%s", e.name);
                return PURR_UNPACK_OUTSIDE;
            }
            if (e.name[strlen(e.name) - 1] == '/') continue; // A folder: the files in it make it
            const uint8_t *local = zip + e.local;
            if (size < 30 || e.local > size - 30 || get32(local) != 0x04034b50u) {
                return broken(why, capacity, "it can't be unpacked from ", e.name);
            }
            const uint64_t data = (uint64_t)e.local + 30 + get16(local + 26) + get16(local + 28);
            if (data > size || e.packed > size - data || (e.method == 0 && e.packed != e.whole) || (e.method != 0 && e.method != 8)) {
                return broken(why, capacity, "it can't be unpacked from ", e.name);
            }
            uint8_t *out = e.method == 8 ? malloc(e.whole ? e.whole : 1) : NULL;
            const bool whole = e.method == 0 || (out && unzip_inflate(zip + data, e.packed, out, e.whole));
            const bool taken = whole && each(user, e.name, e.method == 0 ? zip + data : out, e.whole, e.mode);
            free(out);
            if (!whole) return broken(why, capacity, "it can't be unpacked from ", e.name);
            if (!taken) return PURR_UNPACK_LEFT;
        }
    }
    return PURR_UNPACK_DONE;
}
