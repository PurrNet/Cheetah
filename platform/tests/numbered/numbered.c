// The numbers a build gives its assets, what is in them and its scenes, in a match that goes on in a build that numbers them
// otherwise (purr/layout.h, purr_layout_numbering). One game built twice, as two programs: numbered_before keeps a match
// and its layout in a file (and in a recording), and numbered_after goes on with it, where each number has to be the one that build gives the
// same thing (numbered.purr says so of each). NUMBERED_OBJECTS: a build that keeps every class's value as an object in the
// match's store, going on with a match of one that does or of one that doesn't

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/checkpoint.h"
#include "purr/embed_game.h"
#include "purr/host.h"
#include "purr/migrate.h"
#include "purr/timeline.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

#ifndef KEPT
#define KEPT "numbered.kept"
#endif

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static char said[4096];
static size_t said_size;

void Say(const char *line)
{
    said_size += (size_t)snprintf(said + said_size, sizeof said - said_size, "%s\n", line);
}

static bool all_right(const purr_world *at)
{
    said_size = 0;
    said[0] = 0;
    purr_views_begin(&views, &devices);
    purr_frame(at, at, 1.0f, at, at, 1.0f, &local, &views);
    const bool right = strstr(said, "ball seam: ") && strstr(said, "worn ball seam: ") && strstr(said, "look: ") && strstr(said, "scenes: ")
                    && !strstr(said, "WRONG");
    if (!right) printf("%s", said);
    return right;
}

#ifdef NUMBERED_BEFORE

PURR_TEST(numbered_keeps_a_match_for_the_next_build)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(all_right(&world));
    FILE *f = fopen(KEPT, "wb");
    PURR_REQUIRE(f != NULL);
    uint32_t size = 0, world_size = purr_world_pack(&world, NULL, 0);
    void *layout = purr_layout_pack(&purr_game_layout, &size);
    uint8_t *bytes = malloc(world_size);
    PURR_REQUIRE(layout != NULL && bytes != NULL && purr_world_pack(&world, bytes, world_size) == world_size);
    fwrite(&size, sizeof size, 1, f);
    fwrite(&world_size, sizeof world_size, 1, f);
    fwrite(layout, 1, size, f);
    fwrite(bytes, 1, world_size, f);
    free(layout);
    free(bytes);

    // ...and after it a recording that starts with it
    purr_timeline *recorded = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .layout = &purr_game_layout});
    PURR_REQUIRE(recorded != NULL);
    purr_timeline_begin(recorded, &world, 3u);
    bytes = purr_timeline_save(recorded, 60u, 1u, &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(fwrite(bytes, 1, size, f) == size && fclose(f) == 0);
    free(bytes);
    purr_timeline_destroy(recorded);
    purr_world_free(&world);
    purr_local_free(&local);
}

#else

// The layout and the world the build before kept, each to free
static bool kept(void **layout, uint32_t *layout_size, uint8_t **bytes, uint32_t *size)
{
    FILE *f = fopen(KEPT, "rb");
    if (!f) return false;
    bool ok = fread(layout_size, sizeof *layout_size, 1, f) == 1 && fread(size, sizeof *size, 1, f) == 1;
    *layout = ok ? malloc(*layout_size) : NULL;
    *bytes = ok ? malloc(*size) : NULL;
    ok = *layout && *bytes && fread(*layout, 1, *layout_size, f) == *layout_size && fread(*bytes, 1, *size, f) == *size;
    fclose(f);
    return ok;
}

static bool goes_on(const purr_layout *from, const uint8_t *bytes, const uint32_t size, purr_migration *m)
{
    void *to = NULL;
    uint32_t to_size = 0;
    const bool ok = purr_migrate_world(from, &from->match, bytes, size, &purr_game_layout, &purr_game_layout.match, &to, &to_size, m)
                 && purr_world_unpack(&world, to, to_size);
    if (!ok) printf("refused: %s\n", m->failed);
    free(to);
    return ok;
}

// Whether `said` is `before` and the names of the two things that are gone, in either order (a build goes through its objects first)
static bool both_gone(const char *said, const char *before)
{
    const size_t n = strlen(before);
    const bool right = strncmp(said, before, n) == 0 && (strcmp(said + n, "Crate.prefab, Skin of Ball.prefab") == 0
                                                         || strcmp(said + n, "Skin of Ball.prefab, Crate.prefab") == 0);
    if (!right) printf("gone: %s\n", said);
    return right;
}

// What the schema says of how a build numbers its things: 0 where it says nothing
static uint64_t numbers_said(const purr_layout *l)
{
    static char text[1 << 16];
    PURR_CHECK(purr_schema_json(l, NULL, 1u, 1u, "Numbered", 60u, NULL, text, sizeof text) < sizeof text);
    const char *at = strstr(text, "\"numbers\":\"");
    return at ? strtoull(at + 11, NULL, 16) : 0u;
}

// Two builds whose schemas say the same number their assets alike, so a file beside the game that goes by the numbers is
// known to be of the build (PurrRunner.LoadMap)
PURR_TEST(numbered_schema_says_which_numbers_it_has)
{
    void *block = NULL;
    uint8_t *bytes = NULL;
    uint32_t block_size = 0, size = 0;
    PURR_REQUIRE(kept(&block, &block_size, &bytes, &size));
    const uint64_t now = numbers_said(&purr_game_layout);
    PURR_CHECK(now != 0u && now != numbers_said(purr_layout_unpack(block, block_size)));
    free(block);
    free(bytes);

    // A name isn't a key: an asset moved in the project has the number it had, and so has all that's saved of it
    purr_layout_numbered items[] = {{0, -1, "guid0\tCrate.prefab\nid1\tLid"}, {1, -1, "guid1\tBall.prefab"}};
    purr_layout_numbering of = {"Assets", -1, 0u, false, 2u, items};
    const purr_layout_type types[1] = {0}; // (a layout with none ends before its numberings)
    const purr_layout layout = {.types = types, .numbering_count = 1u, .numberings = &of};
    const uint64_t was = numbers_said(&layout);
    items[0].keys = "guid0\tOld/Crate.prefab\nid1\tCover";
    PURR_CHECK(was != 0u && numbers_said(&layout) == was);
    items[0].keys = "guid0\tCrate.prefab\nid2\tLid";
    PURR_CHECK(numbers_said(&layout) != was);
    of.kept = true; // Made of the key, which no other thing's coming or going changes
    PURR_CHECK(numbers_said(&layout) == 0u);
}

// Numbers made of the things' names are no part of the hash: two builds of one hash can still have other ones for a thing
// whose name has changed and key hasn't, and then a world isn't taken as it is
PURR_TEST(numbered_tells_builds_of_one_hash_apart)
{
    const purr_layout_type types[1] = {0};
    const purr_layout_numbered had[] = {{40, -1, "uid1::Door\tcave::Door"}, {70, -1, "Crate"}};
    const purr_layout_numbered moved[] = {{55, -1, "uid1::Door\tden::Door"}, {70, -1, "Crate"}};
    const purr_layout_numbered gone[] = {{40, -1, "uid1::Door\tcave::Door"}};
    const purr_layout_numbering of[] = {{"Nodes", -1, 0u, true, 2u, had}, {"Nodes", -1, 0u, true, 2u, moved}, {"Nodes", -1, 0u, true, 1u, gone}};
    purr_layout layouts[3];
    purr_host_game builds[3];
    for (int i = 0; i < 3; i++) {
        layouts[i] = (purr_layout){.types = types, .numbering_count = 1u, .numberings = &of[i]};
        builds[i] = (purr_host_game){.game = &purr_game_api, .layout = &layouts[i]};
    }
    PURR_CHECK(purr_layout_numbers_differ(&layouts[0], &layouts[0]) == 0u && purr_same_data(&builds[0], &builds[0]));
    PURR_CHECK(purr_layout_numbers_differ(&layouts[0], &layouts[1]) == 2u && !purr_same_data(&builds[0], &builds[1]));
    PURR_CHECK(purr_layout_numbers_differ(&layouts[0], &layouts[2]) == 1u && purr_same_data(&builds[0], &builds[2]));
    PURR_CHECK(purr_layout_numbers_differ(&layouts[2], &layouts[0]) == 0u); // One more is no other number for the rest
}

PURR_TEST(numbered_goes_on_in_a_build_that_numbers_otherwise)
{
    void *block = NULL;
    uint8_t *bytes = NULL;
    uint32_t block_size = 0, size = 0;
    PURR_REQUIRE(kept(&block, &block_size, &bytes, &size));
    const purr_layout *from = purr_layout_unpack(block, block_size);
    PURR_REQUIRE(from != NULL && purr_layout_numberings(from) == purr_layout_numberings(&purr_game_layout));
    purr_local_init(&local);
    purr_migration m;
    PURR_REQUIRE(goes_on(from, bytes, size, &m));
    PURR_CHECK(all_right(&world));
    // What was shown and is no more, by the name it had, each once
    PURR_CHECK(both_gone(m.gone_named, ""));
    purr_checkpoint_loaded loaded = {.carried = m};
    char lost[600];
    purr_checkpoint_lost(&loaded, lost, sizeof lost);
    PURR_CHECK(both_gone(lost, "gone from this build, so not shown: "));
    // The scenes loaded beside are the same two, whatever the builds name them, and the match goes on
    PURR_CHECK(m.entities_dropped == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(all_right(&world));
    purr_world_free(&world);
    purr_local_free(&local);
    free(block);
    free(bytes);
}

// ...and so does a recording of it, which says what of it this build hasn't
PURR_TEST(numbered_replays_in_a_build_that_numbers_otherwise)
{
    static uint8_t bytes[1 << 20];
    FILE *f = fopen(KEPT, "rb");
    uint32_t before[2] = {0}; // The layout's size and the world's
    PURR_REQUIRE(f != NULL && fread(before, sizeof *before, 2, f) == 2 && fseek(f, (long)(before[0] + before[1]), SEEK_CUR) == 0);
    const size_t size = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    purr_timeline_about about;
    char why[200];
    purr_timeline *replay = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .layout = &purr_game_layout}, bytes, size,
                                               &about, why, sizeof why);
    PURR_REQUIRE(replay != NULL || (printf("refused: %s\n", why), false));
    purr_local_init(&local);
    const purr_world *first = purr_timeline_world(replay, purr_timeline_first(replay));
    PURR_CHECK(first != NULL && all_right(first));
    PURR_CHECK(about.other_layout && both_gone(about.gone_named, ""));
    purr_timeline_destroy(replay);
    purr_local_free(&local);
}

// A recording of a build of the same hash is checked against this one's ticks, unless a thing has another number here
PURR_TEST(numbered_replays_builds_of_one_hash_apart)
{
    purr_layout_numbered items[16];
    purr_layout_numbering of[8];
    const uint32_t count = purr_layout_numberings(&purr_game_layout), things = purr_game_layout.numberings[0].count;
    PURR_REQUIRE(count > 0u && count <= 8u && things > 0u && things <= 16u);
    memcpy(of, purr_game_layout.numberings, count * sizeof *of);
    memcpy(items, of[0].items, things * sizeof *items);
    of[0].kept = true;
    purr_layout layout = purr_game_layout;
    layout.numberings = of;
    purr_world_init(&world, 1.0f / 60.0f);
    const purr_timeline_desc desc = {.game = &purr_game_api, .layout = &layout};
    purr_timeline *recorded = purr_timeline_create(&desc);
    PURR_REQUIRE(recorded != NULL);
    purr_timeline_begin(recorded, &world, 0u);
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(recorded, 60u, 1u, &size);
    PURR_REQUIRE(bytes != NULL);
    for (int moved = 0; moved < 2; moved++) {
        purr_timeline_about about;
        char why[200];
        items[things - 1u].number += moved;
        of[0].items = items;
        purr_timeline *replay = purr_timeline_load(&desc, bytes, size, &about, why, sizeof why);
        PURR_CHECK(replay != NULL && about.other_layout == (moved == 1));
        purr_timeline_destroy(replay);
    }
    free(bytes);
    purr_timeline_destroy(recorded);
    purr_world_free(&world);
}

// A save of a build made before layouts said this loads as it did: every number is the one it was
PURR_TEST(numbered_reads_a_save_that_says_nothing_of_its_numbers)
{
    void *block = NULL;
    uint8_t *bytes = NULL;
    uint32_t block_size = 0, size = 0;
    PURR_REQUIRE(kept(&block, &block_size, &bytes, &size));
    const purr_layout *from = purr_layout_unpack(block, block_size);
    PURR_REQUIRE(from != NULL);
    purr_layout old = *from;
    old.numbering_count = 0;
    purr_layout_type *types = malloc(purr_layout_types_all(from) * sizeof *types);
    memcpy(types, from->types, purr_layout_types_all(from) * sizeof *types);
    old.types = types;
    for (uint32_t i = 0; i < purr_layout_types_all(from); i++) {
        purr_layout_field *fields = malloc((types[i].field_count + 1u) * sizeof *fields);
        if (types[i].field_count) memcpy(fields, types[i].fields, types[i].field_count * sizeof *fields);
        for (uint32_t k = 0; k < types[i].field_count; k++) if (fields[k].kind == PURR_LAYOUT_INT) fields[k].decl = -1;
        types[i].fields = fields;
    }
    purr_migration m;
    PURR_REQUIRE(goes_on(&old, bytes, size, &m));
    PURR_CHECK(!m.gone_named[0] && m.entities_dropped == 0);
    PURR_CHECK(world.Kept.asked == 1 && world.Kept.count == 2);
#ifndef NUMBERED_OBJECTS
    PURR_CHECK(world.Kept.pair.at[0] == 2 && world.Kept.pair.at[1] == 1);
#endif
    purr_world_free(&world);
    for (uint32_t i = 0; i < purr_layout_types_all(from); i++) free((void *)types[i].fields);
    free(types);
    free(block);
    free(bytes);
}

// The block of a layout packed before numberings were said ends where they'd begin, with its types right after: it reads
// as one that has none
PURR_TEST(numbered_reads_a_layout_packed_before_numbers_were_said)
{
    const uint32_t types = ((uint32_t)offsetof(purr_layout, numbering_count) + 7u) & ~7u;
    const uint32_t name = types + (uint32_t)sizeof(purr_layout_type), size = name + 8u;
    PURR_REQUIRE(types < sizeof(purr_layout));
    uint8_t *block = calloc(1, size);
    PURR_REQUIRE(block != NULL);
    const purr_layout root = {.type_count = 1, .match = {.input = -1}, .local = {.input = -1}};
    memcpy(block, &root, offsetof(purr_layout, numbering_count));
    const purr_layout_type type = {.size = 4};
    memcpy(block + types, &type, sizeof type);
    const uintptr_t to_types = types + 1u, to_name = name + 1u; // As a packed pointer is
    memcpy(block + offsetof(purr_layout, types), &to_types, sizeof to_types);
    memcpy(block + types + offsetof(purr_layout_type, name), &to_name, sizeof to_name);
    memcpy(block + name, "Old", 4);
    const purr_layout *old = purr_layout_unpack(block, size);
    PURR_REQUIRE(old != NULL);
    PURR_CHECK(purr_layout_numberings(old) == 0 && strcmp(old->types[0].name, "Old") == 0);
    uint32_t again = 0;
    void *packed = purr_layout_pack(old, &again); // ...and is packed as one of this build's
    const purr_layout *now = packed ? purr_layout_unpack(packed, again) : NULL;
    PURR_CHECK(now != NULL && purr_layout_numberings(now) == 0 && strcmp(now->types[0].name, "Old") == 0);
    free(packed);
    free(block);
}

// One that says what can't be is refused
PURR_TEST(numbered_refuses_a_damaged_layout)
{
    const purr_layout *l = &purr_game_layout;
    const uint32_t count = purr_layout_numberings(l);
    uint32_t parts = 0;
    while (parts < count && (l->numberings[parts].of < 0 || l->numberings[parts].step)) parts++;
    PURR_REQUIRE(parts < count); // Source's nodes, which need the field before them
    for (int spoil = 0; spoil < 4; spoil++) {
        uint32_t size = 0;
        uint8_t *block = purr_layout_pack(l, &size);
        PURR_REQUIRE(block != NULL);
        purr_layout root;
        memcpy(&root, block, sizeof root);
        purr_layout_numbering all[8];
        PURR_REQUIRE(count <= 8);
        const uintptr_t at = (uintptr_t)root.numberings - 1u;
        memcpy(all, block + at, count * sizeof *all);
        if (spoil == 1) all[parts].of = (int32_t)count;
        if (spoil == 2) all[parts].of = (int32_t)parts;
        if (spoil == 3) all[parts].of = parts == 1 ? 2 : 1, all[parts].count = UINT32_MAX;
        memcpy(block + at, all, count * sizeof *all);
        PURR_CHECK((purr_layout_unpack(block, size) != NULL) == (spoil == 0));
        free(block);
    }
}

// One as short as a build's before numberings, whose types say they begin where a longer one's couldn't
PURR_TEST(numbered_refuses_types_inside_the_layout)
{
    const uint32_t size = offsetof(purr_layout, numbering_count);
    for (uintptr_t at = 0; at < size; at += 8u) {
        uint8_t *block = calloc(1, sizeof(purr_layout));
        PURR_REQUIRE(block != NULL);
        const purr_layout root = {.match = {.input = -1}, .local = {.input = -1}};
        memcpy(block, &root, size);
        const uintptr_t types = at + 1u; // As a packed pointer is
        memcpy(block + offsetof(purr_layout, types), &types, sizeof types);
        PURR_CHECK(purr_layout_unpack(block, size) == NULL);
        free(block);
    }
}

#endif
