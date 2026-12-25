#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_local local;
static purr_views views;

static bool default_is(const SkinCorner *v, const int32_t length)
{
    return v->textLength == length && v->glow == (float)length && v->fromConstant == length && v->fromNested == length
        && v->fromOperator == length + 1 && v->fromMesh == length && v->byteCount == 300 && v->noteCount == 2;
}

static bool defaults_are(const char *name, const uint32_t kind, const uint32_t models, const int32_t length)
{
    const purr_pack_entry *e = purr_pack_find(name, kind);
    if (!e) return false;
    uint32_t total = 0, k = 0;
    for (;; k++) {
        uint32_t count;
        const SkinCorner *v = purr_pack_skinned_open(e, k, sizeof(SkinCorner), &count);
        if (!v) break;
        total += count;
        for (uint32_t i = 0; i < count; i++) {
            if (!default_is(&v[i], length)) return false;
        }
    }
    return k == models && total == models * 4u;
}

static uint64_t check_defaults(const int32_t length)
{
    PURR_CHECK(defaults_are("skinOne", PURR_PACK_SKINNED, 1u, length));
    PURR_CHECK(defaults_are("skinMany", PURR_PACK_SKINNEDS, 2u, length));
    PURR_CHECK(defaults_are("skinNamed", PURR_PACK_SKINNED_MAP, 2u, length));
    const purr_skinned_lists model = purr_pack_skinned_of(purr_pack_find("skinOne", PURR_PACK_SKINNED), sizeof(SkinCorner));
    uint64_t version = 0;
    PURR_CHECK(purr_pack_list_version(model.vertices, sizeof(SkinCorner), &version) && version != 0);
    return version;
}

// What the view read at the last frame (skinned_defaults.purr's Show): the image's size and first cell, how many
// corners each of the five models handed over, the ones that weren't as expected (a model without four corners, a
// default that isn't `seen_length`'s), and a hash of every corner's bytes in the order the view read them.
#define MODELS 5

static purr_int2 logo_size;
static purr_color logo_cell;
static int32_t seen_length;
static uint32_t seen_corners[MODELS];
static uint32_t seen_wrong;
static purr_sha256 seen_content;
static uint8_t seen_hash[32];

void SawLogo(const purr_int2 size, const purr_color cell)
{
    logo_size = size;
    logo_cell = cell;
}

void SawCorner(const int32_t model, const int32_t corners, const SkinCorner corner)
{
    if (model < 0 || model >= MODELS || corners != 4 || !default_is(&corner, seen_length)) seen_wrong++;
    else seen_corners[model]++;
    purr_sha256_add(&seen_content, &corner, sizeof corner);
}

static void frame(const int32_t length)
{
    seen_length = length;
    seen_wrong = 0;
    memset(seen_corners, 0, sizeof seen_corners);
    purr_sha256_init(&seen_content);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_sha256_end(&seen_content, seen_hash);
    // The singleton's model, the list's two and the map's two: four corners each, with their defaults
    PURR_CHECK(seen_wrong == 0u);
    for (uint32_t i = 0; i < MODELS; i++) PURR_CHECK(seen_corners[i] == 4u);
}

static uint32_t bits_of(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

// Change only an ordinary dependency; canonical model bytes and geometry stay
// untouched. The compiled defaults still require the original dependency.
static uint8_t *pack_with_rules(const char *text)
{
    uint8_t *bytes = malloc(purr_game_pack_size);
    if (!bytes) return NULL;
    memcpy(bytes, purr_game_pack, purr_game_pack_size);
    const purr_pack_header *h = (const purr_pack_header *)(const void *)bytes;
    purr_pack_entry *entries = (purr_pack_entry *)(void *)(bytes + sizeof *h);
    uint8_t named[32];
    purr_sha256_of("laterRules", strlen("laterRules"), named);
    const size_t size = strlen(text);
    for (uint32_t i = 0; i < h->entries; i++) {
        purr_pack_entry *e = &entries[i];
        if (e->kind != PURR_PACK_TEXT || memcmp(e->name, named, sizeof named)) continue;
        if (size > e->size) break;
        purr_block *b = (purr_block *)(void *)(bytes + h->region_at + e->offset);
        b->a = b->b = (uint32_t)size;
        memcpy(b + 1, text, size + 1u);
        e->size = e->extra = (uint32_t)size;
        return bytes;
    }
    free(bytes);
    return NULL;
}

// Change only the image no default reads: the red of its first cell, in the chunk at the grid's start, by its lowest
// bit, and the grid's version with it.
static uint8_t *pack_with_logo(void)
{
    uint8_t *bytes = malloc(purr_game_pack_size);
    if (!bytes) return NULL;
    memcpy(bytes, purr_game_pack, purr_game_pack_size);
    const purr_pack_header *h = (const purr_pack_header *)(const void *)bytes;
    const purr_pack_entry *entries = (const purr_pack_entry *)(const void *)(bytes + sizeof *h);
    uint8_t named[32];
    purr_sha256_of("logo", strlen("logo"), named);
    for (uint32_t i = 0; i < h->entries; i++) {
        const purr_pack_entry *e = &entries[i];
        if (e->kind != PURR_PACK_GRID || memcmp(e->name, named, sizeof named)) continue;
        purr_block *b = (purr_block *)(void *)(bytes + h->region_at + e->offset);
        const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(b + 1);
        if (!d->records) break;
        const purr_grid_record *first = purr_grid_records(d);
        if (first->chunk[0] || first->chunk[1] || first->block < PURR_PACK_BASE) break;
        uint8_t *cells = bytes + h->region_at + (first->block - PURR_PACK_BASE);
        cells[0] ^= 1u;
        b->a ^= 1u;
        return bytes;
    }
    free(bytes);
    return NULL;
}

// Keep the canonical model, indices, layout and dependency bytes intact, but
// change a source-filled typed attribute that match code can own and read.
static uint8_t *pack_with_source_position(void)
{
    uint8_t *bytes = malloc(purr_game_pack_size);
    if (!bytes) return NULL;
    memcpy(bytes, purr_game_pack, purr_game_pack_size);
    const purr_pack_header *h = (const purr_pack_header *)(const void *)bytes;
    const purr_pack_entry *entries = (const purr_pack_entry *)(const void *)(bytes + sizeof *h);
    uint8_t named[32];
    purr_sha256_of("skinOne", strlen("skinOne"), named);
    for (uint32_t i = 0; i < h->entries; i++) {
        const purr_pack_entry *e = &entries[i];
        if (e->kind != PURR_PACK_SKINNED || memcmp(e->name, named, sizeof named)) continue;
        purr_skinned_lists model;
        memcpy(&model, bytes + h->region_at + e->offset + sizeof(purr_block), sizeof model);
        const uint64_t at = purr_handle_offset(model.vertices.at) - PURR_PACK_BASE;
        SkinCorner *vertices = (SkinCorner *)(void *)(bytes + h->region_at + at + sizeof(purr_block));
        vertices[0].position.x += 17.0f;
        return bytes;
    }
    free(bytes);
    return NULL;
}

static void check_owned(void)
{
    purr_text_use(&world.heap, &local.heap);
    uint32_t count;
    const SkinCorner *loaded = purr_pack_skinned_open(purr_pack_find("skinOne", PURR_PACK_SKINNED), 0u, sizeof *loaded, &count);
    PURR_REQUIRE(loaded && count == 4u);
    const purr_list vertices = world.Saved.model.vertices;
    PURR_CHECK(!purr_pack_holds(vertices.at) && purr_list_count(vertices) == 4);
    for (int32_t i = 0; i < purr_list_count(vertices); i++) {
        const SkinCorner *v = purr_list_at(vertices, i, sizeof *v);
        PURR_CHECK(v && default_is(v, 26));
        PURR_CHECK(v && !memcmp(&v->position, &loaded[i].position, sizeof v->position));
    }
}

PURR_TEST(skinned_defaults_reject_changed_dependencies_and_keep_the_loaded_pack)
{
    uint8_t *changed = pack_with_rules("updated"), *same = pack_with_rules("zyxwvutsrqponmlkjihgfedcba");
    uint8_t *geometry = pack_with_source_position();
    PURR_REQUIRE(changed && same && geometry);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    const uint64_t original = check_defaults(26);
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    check_owned();
    const uint64_t hash = purr_world_hash(&world);
    frame(26);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    PURR_CHECK(check_defaults(26) == original);
    frame(26);
    const purr_pack_entry *before = purr_pack_find("skinOne", PURR_PACK_SKINNED);
    PURR_REQUIRE(before != NULL);
    uint8_t seen_before[32];
    memcpy(seen_before, seen_hash, sizeof seen_before);
    const uint8_t *rejected[] = {changed, changed, same, geometry};
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; i++) {
        PURR_CHECK(!purr_assets_load(rejected[i], purr_game_pack_size));
        PURR_CHECK(purr_pack_find("skinOne", PURR_PACK_SKINNED) == before);
        PURR_CHECK(check_defaults(26) == original && purr_world_hash(&world) == hash);
        check_owned();
        frame(26);
        PURR_CHECK(!memcmp(seen_before, seen_hash, sizeof seen_before));
    }
    // An ordinary asset outside the defaults' dependency tree still reloads: the view reads its changed cell.
    uint8_t *visual = pack_with_logo();
    PURR_REQUIRE(visual != NULL);
    PURR_CHECK(logo_size.x == 8 && logo_size.y == 6);
    const uint32_t red = bits_of(logo_cell.r);
    PURR_REQUIRE(purr_assets_load(visual, purr_game_pack_size));
    PURR_CHECK(check_defaults(26) == original && purr_world_hash(&world) == hash);
    check_owned();
    frame(26);
    PURR_CHECK(logo_size.x == 8 && logo_size.y == 6 && bits_of(logo_cell.r) == (red ^ 1u));
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    PURR_CHECK(check_defaults(26) == original);
    frame(26);
    PURR_CHECK(bits_of(logo_cell.r) == red);
    free(changed);
    free(same);
    free(geometry);
    free(visual);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}
