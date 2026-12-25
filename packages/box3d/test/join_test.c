// A bounded host with no window. The writer saves a world, the hash it
// reaches ten ticks later, that later world as deltas of the first, and the
// hash ten ticks after that; each reader starts in another process, with none
// of Box3D's state and without having called a system before unpacking it.
//
// The deltas are the ways a machine with a world is sent a later one
// (purr/resident.h, The field in a delta): `near` from the earlier world as a
// base both have, `needed` from what a machine with the earlier world said it
// lacks. Each is made by a process that stepped the earlier world and read by
// one that unpacked it, so the physics world's bytes are the same bytes on
// both, or the delta is turned down: the file a build of one platform writes
// is read by a build of another the same way.
//
// `same` is that alone, in one process: a world that was stepped, the world
// its bytes unpack to, and that world brought back from its pages all give the
// same bytes, and where they don't the two are left in files to compare.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BOX3D_JOIN_HEADER
#define BOX3D_JOIN_HEADER "game.h"
#endif
#include BOX3D_JOIN_HEADER
#include "purr/net.h"

static purr_world world;
static purr_world base;

static void tick(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static void put(purr_writer *out, const uint8_t *bytes, const uint32_t size)
{
    purr_write_u32(out, size);
    purr_write_bytes(out, bytes, size);
}

static bool write_state(const char *path)
{
    enum { LACKS_MOST = 1 << 16 };
    purr_world_init(&world, 1.0f / 60.0f);
    tick(20);
    const uint64_t hash = purr_world_hash(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    if (!bytes) return false;
    if (purr_world_pack(&world, bytes, size) != size) {
        free(bytes);
        return false;
    }
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, NULL, NULL, 0, &delta_size);
    if (!delta) {
        free(bytes);
        return false;
    }
    purr_world_copy(&base, &world);
    tick(10);
    const uint64_t after = purr_world_hash(&world);
    // The world ten ticks on, from the earlier one both have...
    uint32_t near_size = 0;
    uint8_t *near = purr_world_pack_delta(&world, &base, NULL, 0, &near_size);
    purr_world_free(&base);
    // ...and from what a machine that unpacked the earlier one says it lacks of it
    uint32_t list_size = 0;
    uint8_t *list = purr_world_hash_pages(&world, &list_size);
    uint8_t *lacks = malloc(LACKS_MOST);
    bool ok = near && list && lacks && purr_world_unpack(&base, bytes, size);
    const uint32_t lacks_size = ok ? purr_world_need_pages(&base, list, list_size, lacks, LACKS_MOST) : 0u;
    purr_world_free(&base);
    uint32_t needed_size = 0;
    uint8_t *needed = ok ? purr_world_pack_delta(&world, NULL, lacks, lacks_size, &needed_size) : NULL;
    ok = ok && needed;
    tick(10);
    purr_writer out = {.grows = true};
    purr_write_u64(&out, hash);
    purr_write_u64(&out, after);
    purr_write_u64(&out, purr_world_hash(&world));
    put(&out, bytes, size);
    put(&out, delta, delta_size);
    put(&out, near, near_size);
    put(&out, list, list_size);
    put(&out, lacks, lacks_size);
    put(&out, needed, needed_size);
    free(bytes);
    free(delta);
    free(near);
    free(list);
    free(lacks);
    free(needed);
    FILE *file = fopen(path, "wb");
    ok = ok && file && !out.overflow;
    if (file) {
        ok = ok && fwrite(out.data, 1, out.size, file) == out.size;
        ok = fclose(file) == 0 && ok;
    }
    printf("    the world packed %u bytes, as a delta of nothing %u, of the world ten ticks before %u, of what a machine with that one lacks %u (asked with %u, answered with %u)\n",
           size, delta_size, near_size, needed_size, list_size, lacks_size);
    free(out.data);
    purr_world_free(&world);
    return ok;
}

typedef struct part {
    const uint8_t *bytes;
    uint32_t size;
} part;

static part take(purr_reader *in)
{
    const uint32_t size = purr_read_u32(in);
    return (part){purr_read_bytes(in, size), size};
}

typedef enum way { WHOLE, FROM_NOTHING, NEAR, NEEDED } way;

static bool read_state(const char *path, const way how)
{
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = fseek(file, 0, SEEK_END) == 0;
    const long length = ok ? ftell(file) : -1;
    ok = ok && length >= 48 && (uint64_t)length <= UINT32_MAX && fseek(file, 0, SEEK_SET) == 0;
    uint8_t *bytes = ok ? malloc((size_t)length) : NULL;
    ok = ok && bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length;
    ok = fclose(file) == 0 && ok;
    if (!ok) {
        free(bytes);
        return false;
    }
    purr_reader in = {bytes, (uint32_t)length, 0, false};
    const uint64_t hash = purr_read_u64(&in);
    const uint64_t after = purr_read_u64(&in);
    const uint64_t later = purr_read_u64(&in);
    const part whole = take(&in);
    const part parts = take(&in);
    const part near = take(&in);
    const part list = take(&in);
    const part lacks = take(&in);
    const part needed = take(&in);
    ok = !in.failed && in.at == in.size;
    // The process has called no Box3D function before this: registration
    // belongs to library loading, not to its first simulation tick.
    if (how == WHOLE || how == FROM_NOTHING) {
        ok = ok && (how == FROM_NOTHING ? purr_world_unpack_delta(&world, NULL, parts.bytes, parts.size)
                                        : purr_world_unpack(&world, whole.bytes, whole.size));
        ok = ok && world.Box3D_Physics.state.pages && purr_world_hash(&world) == hash;
        if (ok) {
            tick(10);
            ok = purr_world_hash(&world) == after;
        }
    } else {
        ok = ok && purr_world_unpack(&base, whole.bytes, whole.size) && purr_world_hash(&base) == hash;
        if (ok && how == NEEDED) { // It says what the writer took a machine like it to say
            uint8_t *said = malloc(lacks.size + 1u);
            ok = said && purr_world_need_pages(&base, list.bytes, list.size, said, lacks.size + 1u) == lacks.size
                && memcmp(said, lacks.bytes, lacks.size) == 0;
            free(said);
        }
        const part delta = how == NEAR ? near : needed;
        ok = ok && purr_world_unpack_delta(&world, &base, delta.bytes, delta.size);
        ok = ok && world.Box3D_Physics.state.pages && purr_world_hash(&world) == after;
        purr_world_free(&base);
    }
    if (ok) { // Either way it's the world ten ticks on now, and goes on as the writer's did
        tick(10);
        ok = purr_world_hash(&world) == later;
    }
    purr_world_free(&world);
    free(bytes);
    return ok;
}

// Whether two packings of the physics world are the same bytes. Where they aren't it says how many differ, and
// `path` with ".differ" after it gets both, each after its size, for whoever looks into why.
static bool same(const purr_writer *stepped, const purr_writer *other, const char *what, const char *path)
{
    if (stepped->size == other->size && memcmp(stepped->data, other->data, stepped->size) == 0) return true;
    uint32_t differ = 0;
    uint32_t first = UINT32_MAX;
    for (uint32_t i = 0; i < stepped->size && i < other->size; i++) {
        if (stepped->data[i] == other->data[i]) continue;
        differ++;
        if (first == UINT32_MAX) first = i;
    }
    printf("    the world as its step left it packs %u bytes and the one %s %u: %u differ, the first at %u\n", stepped->size, what,
           other->size, differ, first);
    char name[512];
    snprintf(name, sizeof name, "%s.differ", path);
    FILE *file = fopen(name, "wb");
    if (file) {
        fwrite(&stepped->size, 1, sizeof stepped->size, file);
        fwrite(stepped->data, 1, stepped->size, file);
        fwrite(&other->size, 1, sizeof other->size, file);
        fwrite(other->data, 1, other->size, file);
        fclose(file);
    }
    return false;
}

// The physics world packs to the same bytes however a machine came to have it: stepped and still in the
// library's memory, brought back from the world's pages, or unpacked from those bytes. A delta against a base
// both machines have is made with the one's and read with the other's (purr/resident.h), so bytes that said how
// a world was come by would have it turned down.
static bool same_bytes(const char *path)
{
    purr_world_init(&world, 1.0f / 60.0f);
    tick(20);
    purr_writer stepped = {.grows = true}; // Before anything brings another state into the library's memory
    purr_resident_pack(&world.Box3D_Physics.state, &stepped);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    bool ok = bytes && purr_world_pack(&world, bytes, size) == size && purr_world_unpack(&base, bytes, size);
    free(bytes);
    purr_writer unpacked = {.grows = true};
    purr_writer back = {.grows = true};
    if (ok) {
        purr_resident_pack(&base.Box3D_Physics.state, &unpacked);
        purr_resident_pack(&world.Box3D_Physics.state, &back); // From its pages: the memory had the unpacked one's
    }
    ok = ok && stepped.size > 12u && !stepped.overflow && !unpacked.overflow && !back.overflow;
    ok = ok && same(&stepped, &unpacked, "unpacked from its bytes", path);
    ok = ok && same(&stepped, &back, "brought back from its pages", path);
    if (ok) { // ...and the two go on to the same world
        tick(10);
        const uint64_t after = purr_world_hash(&world);
        for (int i = 0; i < 10; i++) purr_world_tick(&base);
        ok = purr_world_hash(&base) == after;
    }
    free(stepped.data);
    free(unpacked.data);
    free(back.data);
    purr_world_free(&base);
    purr_world_free(&world);
    return ok;
}

int main(const int argc, char **argv)
{
    if (argc != 3) return 2;
    bool ok;
    if (strcmp(argv[1], "write") == 0) ok = write_state(argv[2]);
    else if (strcmp(argv[1], "same") == 0) ok = same_bytes(argv[2]);
    else if (strcmp(argv[1], "read") == 0) ok = read_state(argv[2], WHOLE);
    else if (strcmp(argv[1], "delta") == 0) ok = read_state(argv[2], FROM_NOTHING);
    else if (strcmp(argv[1], "near") == 0) ok = read_state(argv[2], NEAR);
    else if (strcmp(argv[1], "needed") == 0) ok = read_state(argv[2], NEEDED);
    else return 2;
    printf("%s: Box3D %s in a fresh process\n", ok ? "ok" : "FAIL", argv[1]);
    return ok ? 0 : 1;
}
