#define _FILE_OFFSET_BITS 64 // Archives past 2 GiB, where long is 32 bits
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fseeko, chmod
#endif

#include "unzip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define seek64 _fseeki64
#define tell64 _ftelli64
#else
#include <sys/stat.h>
#define seek64 fseeko
#define tell64 ftello
#endif

#include "say.h"
#include "sys.h"

uint32_t rtc_crc32(const void *data, size_t size); // The platform layer's, which purr builds in (platform/src/rtc)

// ---------------------------------------------------------------------------
// The archive: its central directory lists the entries, each with its local
// header and data where the directory says.

static uint32_t get16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | get16(p + 2) << 16;
}

static uint64_t get64(const uint8_t *p)
{
    return get32(p) | (uint64_t)get32(p + 4) << 32;
}

static bool read_at(FILE *f, const uint64_t at, void *out, const size_t size)
{
    return seek64(f, (int64_t)at, SEEK_SET) == 0 && fread(out, 1, size, f) == size;
}

// Says why `archive` can't be unpacked; nothing for NULL, when it's only asked about.
static bool fail(const char *archive, const char *why)
{
    if (archive) say_error("can't unpack %s: %s", archive, why);
    return false;
}

// Where the directory starts, how big it is and how many entries it lists,
// from the end of the archive (ZIP64's, when the counts don't fit).
static bool find_directory(FILE *f, const char *archive, uint64_t *start, uint64_t *size, uint64_t *count)
{
    if (seek64(f, 0, SEEK_END) != 0) return fail(archive, "can't read it");
    const uint64_t length = (uint64_t)tell64(f);
    if (length < 22) return fail(archive, "it isn't a zip");
    const size_t tail = length < 65536 + 22 ? (size_t)length : 65536 + 22; // The end, and a comment that long
    uint8_t *buf = malloc(tail);
    if (!buf || !read_at(f, length - tail, buf, tail)) {
        free(buf);
        return fail(archive, "can't read it");
    }
    size_t end = SIZE_MAX;
    for (size_t i = tail - 22 + 1; i-- > 0;) {
        if (get32(buf + i) == 0x06054b50) {
            end = i;
            break;
        }
    }
    if (end == SIZE_MAX) {
        free(buf);
        return fail(archive, "it isn't a zip");
    }
    *count = get16(buf + end + 10);
    *size = get32(buf + end + 12);
    *start = get32(buf + end + 16);
    const uint64_t end_at = length - tail + end;
    free(buf);
    if (*count == 0xffff || *size == 0xffffffffu || *start == 0xffffffffu) { // ZIP64: its locator is just before
        uint8_t locator[20], record[56];
        if (end_at < 20 || !read_at(f, end_at - 20, locator, 20) || get32(locator) != 0x07064b50) {
            return fail(archive, "its ZIP64 end record is missing");
        }
        if (!read_at(f, get64(locator + 8), record, 56) || get32(record) != 0x06064b50) {
            return fail(archive, "its ZIP64 end record is broken");
        }
        *count = get64(record + 32);
        *size = get64(record + 40);
        *start = get64(record + 48);
    }
    return true;
}

// An entry's sizes and offset past 4 GiB are in its ZIP64 extra field.
static void zip64_sizes(const uint8_t *extra, const size_t extra_size, uint64_t *uncompressed, uint64_t *compressed,
                        uint64_t *offset)
{
    for (size_t at = 0; at + 4 <= extra_size;) {
        const uint32_t id = get16(extra + at), size = get16(extra + at + 2);
        if (at + 4 + size > extra_size) return;
        if (id == 0x0001) {
            const uint8_t *p = extra + at + 4;
            size_t left = size;
            if (*uncompressed == 0xffffffffu && left >= 8) *uncompressed = get64(p), p += 8, left -= 8;
            if (*compressed == 0xffffffffu && left >= 8) *compressed = get64(p), p += 8, left -= 8;
            if (*offset == 0xffffffffu && left >= 8) *offset = get64(p);
            return;
        }
        at += 4 + size;
    }
}

static bool extract(FILE *f, const char *archive, const char *dir, const char *to, const uint64_t local,
                    const uint64_t compressed, const uint64_t uncompressed, const uint32_t method, const uint32_t crc,
                    const uint32_t mode)
{
    uint8_t header[30];
    if (!read_at(f, local, header, 30) || get32(header) != 0x04034b50) return fail(archive, "an entry's header is broken");
    const uint64_t data_at = local + 30 + get16(header + 26) + get16(header + 28);
    if (compressed > ((uint64_t)1 << 32) || uncompressed > ((uint64_t)1 << 32)) return fail(archive, "an entry is too big");
    uint8_t *in = malloc(compressed ? (size_t)compressed : 1);
    uint8_t *out = method == 0 ? in : malloc(uncompressed ? (size_t)uncompressed : 1);
    bool ok = in && out && (compressed == 0 || read_at(f, data_at, in, (size_t)compressed));
    if (ok && method == 8) ok = unzip_inflate(in, (size_t)compressed, out, (size_t)uncompressed);
    else if (ok && method == 0) ok = compressed == uncompressed;
    else ok = false;
    if (ok) ok = rtc_crc32(out, (size_t)uncompressed) == crc;
    char *path = path_join(dir, to);
    if (ok) {
        char *folder = path_dir(path);
        sys_mkdirs(folder);
        free(folder);
        ok = sys_write_file(path, (const char *)out, (size_t)uncompressed);
#ifndef _WIN32
        if (ok && (mode & 0111)) chmod(path, (mode_t)(mode & 0777));
#else
        (void)mode;
#endif
        if (!ok) say_cant_write(path);
    } else {
        fail(archive, method != 0 && method != 8 ? "an entry uses an unsupported compression method" : "an entry is damaged");
    }
    free(path);
    if (out != in) free(out);
    free(in);
    return ok;
}

// The archive's directory, read whole; NULL after saying what's wrong.
static uint8_t *read_directory(FILE *f, const char *archive, uint64_t *size, uint64_t *count)
{
    uint64_t start;
    if (!find_directory(f, archive, &start, size, count)) return NULL;
    uint8_t *directory = *size < ((uint64_t)1 << 31) ? malloc((size_t)*size ? (size_t)*size : 1) : NULL;
    if (!directory || !read_at(f, start, directory, (size_t)*size)) {
        free(directory);
        fail(archive, "can't read its directory");
        return NULL;
    }
    return directory;
}

// One of the directory's entries.
typedef struct entry {
    const uint8_t *record;
    size_t name_size;
    uint64_t compressed, uncompressed, local;
} entry;

// The entry at `at` in the directory, which moves to the next; false if it's broken.
static bool next_entry(const uint8_t *directory, const uint64_t size, size_t *at, entry *out)
{
    if (*at + 46 > size || get32(directory + *at) != 0x02014b50) return false;
    const uint8_t *e = directory + *at;
    const size_t name_size = get16(e + 28), extra_size = get16(e + 30), comment_size = get16(e + 32);
    if (*at + 46 + name_size + extra_size + comment_size > size) return false;
    *out = (entry){e, name_size, get32(e + 20), get32(e + 24), get32(e + 42)};
    zip64_sizes(e + 46 + name_size, extra_size, &out->uncompressed, &out->compressed, &out->local);
    *at += 46 + name_size + extra_size + comment_size;
    return true;
}

bool unzip(const char *archive, const char *dir, const unzip_filter wanted, void *user)
{
    FILE *f = fopen(archive, "rb");
    if (!f) return fail(archive, "can't open it");
    uint64_t size, count;
    uint8_t *directory = read_directory(f, archive, &size, &count);
    if (!directory) {
        fclose(f);
        return false;
    }
    bool ok = true;
    size_t at = 0;
    for (uint64_t i = 0; ok && i < count; i++) {
        entry item;
        if (!next_entry(directory, size, &at, &item)) {
            ok = fail(archive, "its directory is broken");
            break;
        }
        const uint8_t *e = item.record;
        const uint32_t method = get16(e + 10), crc = get32(e + 16);
        char name[1024];
        const size_t n = item.name_size < sizeof name - 1 ? item.name_size : sizeof name - 1;
        memcpy(name, e + 46, n);
        name[n] = '\0';
        for (char *c = name; *c; c++) {
            if (*c == '\\') *c = '/';
        }
        char to[1024];
        // Folders are made for the files in them
        const bool folder = n > 0 && name[n - 1] == '/';
        if (!folder && wanted(user, name, to, sizeof to)) {
            if (!unzip_stays(name)) {
                ok = fail(archive, "it has a file that would land outside its folder, so it may have been tampered with");
                break;
            }
            const uint32_t mode = get16(e + 4) >> 8 == 3 ? get32(e + 38) >> 16 : 0; // Unix attributes, from Unix zips
            ok = extract(f, archive, dir, to, item.local, item.compressed, item.uncompressed, method, crc, mode);
        }
    }
    free(directory);
    fclose(f);
    return ok;
}
