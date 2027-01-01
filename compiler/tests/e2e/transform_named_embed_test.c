// transform_named.purr built for another program (EMBED). Its debugger writes the match's fields
// (purr_embed_game.write_match_field, an Inspector's change in Play): a reference the code asks the place of, which no
// code writes, takes the entities that have one and refuses one the build made without its Transform, whose place
// would read as none. Built again with its lists and arrays as objects (PURR_TRANSFORM_NAMED_STORED), whose fields keep numbers.

#include <stddef.h>
#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world w;

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

static bool put(const char *type, const size_t offset, const purr_entity e, const void *value, const size_t size)
{
    return purr_game_embed.write_match_field(&w, type_named(type), (uint32_t)offset, e.birth, e.lineage, value, (uint32_t)size);
}

// A list of entities as another program says one: its handle, then the entries' count, the one's place and its bytes
static bool put_points(const purr_entity e, const purr_entity *points, const uint32_t count)
{
    uint8_t said[sizeof(purr_list) + 12 + 4 * sizeof(purr_entity)] = {0};
    const uint32_t handle = 1, entries = 1, entry[2] = {0, count * (uint32_t)sizeof(purr_entity)};
    purr_list list = {0};
    memcpy(&list.at, &handle, sizeof handle);
    memcpy(said, &list, sizeof list);
    memcpy(said + sizeof list, &entries, 4);
    memcpy(said + sizeof list + 4, entry, 8);
    memcpy(said + sizeof list + 12, points, entry[1]);
    return put("Spawner", offsetof(Spawner, points), e, said, sizeof list + 12 + entry[1]);
}

PURR_TEST(transform_named_a_debugger_puts_no_entity_without_a_place_where_one_is_asked)
{
    purr_world_init(&w, 1.0f / 30.0f);
    purr_world_tick(&w);
    uint32_t count;
    const purr_entity *all = purr_entities_ordered(&w.entities, &count);
    purr_entity hunter = {0}, yard = {0}, guard = {0}, placed = {0}, bare = {0};
    for (uint32_t i = 0; i < count; i++) {
        if (purr_has_Chaser(&w, all[i])) hunter = all[i];
        if (purr_has_Spawner(&w, all[i])) yard = all[i];
        if (purr_has_Patrol(&w, all[i])) guard = all[i];
        if (purr_has_Beacon(&w, all[i])) placed = all[i];
        if (purr_has_Health(&w, all[i]) && !purr_has_Transform(&w, all[i])) bare = all[i];
    }
    PURR_REQUIRE(!purr_entity_is_null(hunter) && !purr_entity_is_null(yard) && !purr_entity_is_null(guard));
    PURR_REQUIRE(purr_has_Transform(&w, placed) && !purr_entity_is_null(bare));

    PURR_CHECK(put("Chaser", offsetof(Chaser, target), hunter, &placed, sizeof placed));
    PURR_CHECK(purr_entity_equal(purr_get_Chaser(&w, hunter).target, placed));
    PURR_CHECK(!put("Chaser", offsetof(Chaser, target), hunter, &bare, sizeof bare));
    PURR_CHECK(purr_entity_equal(purr_get_Chaser(&w, hunter).target, placed)); // As it was
    const purr_entity none = {0};
    PURR_CHECK(put("Chaser", offsetof(Chaser, target), hunter, &none, sizeof none));
    // The hunter's owner is asked for its Health alone: any entity can be it
    PURR_CHECK(put("Chaser", offsetof(Chaser, owner), hunter, &bare, sizeof bare));
    PURR_CHECK(purr_entity_equal(purr_get_Chaser(&w, hunter).owner, bare));

    const purr_entity good[3] = {placed, none, yard}, bad[3] = {placed, bare, yard};
    PURR_CHECK(put("Patrol", offsetof(Patrol, posts), guard, good, sizeof good));
    PURR_CHECK(!put("Patrol", offsetof(Patrol, posts), guard, bad, sizeof bad));
#ifndef PURR_TRANSFORM_NAMED_STORED
    PURR_CHECK(purr_entity_is_null(purr_get_Patrol(&w, guard).posts.at[1]));
#endif

    PURR_CHECK(put_points(yard, good, 3));
    PURR_CHECK(!put_points(yard, bad, 3));
#ifndef PURR_TRANSFORM_NAMED_STORED
    purr_text_use(&w.heap, NULL);
    PURR_CHECK(purr_list_count(purr_get_Spawner(&w, yard).points) == 3);
#endif
    purr_world_tick(&w);
    purr_world_free(&w);
}
