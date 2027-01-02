// What a native host's differ (purr/embed_view.h) says of objects that hold themselves (objects_ring_given.purr, and with
// OWN_KIND those that do with no list between, objects_own_given.purr): a field is another where something it comes to is, and
// not for where a packet has it.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

static bool every(const int32_t was, const int32_t now, const int32_t ticks) { return now / ticks != was / ticks; }

// Which fields of Graph change, its last field's ticks from `was` to `now`. And a field nothing changes, whose handle moves
#ifdef OWN_KIND
enum { FIELDS = 9, STILL = 8, STILL_AT = 0 };
static bool changes(const uint32_t field, const int32_t was, const int32_t now)
{
    if (field < 2u) return every(was, now, 6);                              // head, tail: the last of the first's
    if (field == 2u || field == 4u || field == 5u) return every(was, now, 4); // ring, road, all: each comes to the one that changes
    return field == 6u && (now - was) % 2;                                  // maybe; none, far, sea
}
#else
enum { FIELDS = 6, STILL = 3, STILL_AT = 8 };
static bool changes(const uint32_t field, const int32_t was, const int32_t now)
{
    return field < 3u && every(was, now, 4); // nodes, first, roads: each comes to the one that changes; tree, deep, far
}
#endif

PURR_TEST(embed_rings_are_compared_by_what_they_come_to)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    char error[200] = "";
    const char *json = purr_embed_schema(e, &size);
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    PURR_REQUIRE(schema != NULL);
    purr_view_diff *diff = purr_view_diff_create(schema);
    PURR_REQUIRE(diff != NULL);
    const purr_view_type *const type = purr_view_schema_find_type(schema, "Graph");
    PURR_REQUIRE(type && type->has_strings && type->field_count == FIELDS + 1u);
    int32_t ticks = 0;
    uint32_t moved = 0, seen = 0;
    for (int frame = 0; frame < 400 && ticks < 30; frame++) {
        purr_embed_frame(e, 1.0f / 90.0f, NULL, 800.0f, 600.0f);
        const uint8_t *bytes = purr_embed_view(e, &size);
        purr_view_packet packet;
        PURR_REQUIRE(bytes && purr_view_diff_open(diff, &packet, bytes, size, error, sizeof error));
        PURR_REQUIRE(purr_view_diff_update(diff, &packet));
        const uint8_t *value = NULL;
        uint32_t length = 0;
        if (!purr_view_diff_singleton_changed(diff, PURR_PACKET_SINGLETON, type->id, &value, &length)) continue;
        const uint8_t *const before = purr_view_diff_singleton_before(diff, PURR_PACKET_SINGLETON, type->id, length);
        const int32_t was = ticks;
        memcpy(&ticks, value + type->fields[FIELDS].offset, sizeof ticks);
        if (!before || !was) continue;
        for (uint32_t i = 0; i < FIELDS; i++) {
            const bool other = purr_view_diff_field_changed(diff, type->id, i, value, before, length);
            if (other != changes(i, was, ticks)) printf("%s, %d to %d: %d\n", type->fields[i].name, was, ticks, other);
            PURR_CHECK(other == changes(i, was, ticks));
            seen += other;
        }
        uint32_t places[2];
        memcpy(&places[0], value + type->fields[STILL].offset + STILL_AT, 4);
        memcpy(&places[1], before + type->fields[STILL].offset + STILL_AT, 4);
        moved += places[0] != places[1];
    }
    PURR_CHECK(ticks >= 30 && seen >= 3u * 6u && moved);
    purr_view_diff_free(diff);
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}
