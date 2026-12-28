// Check packet places across the shared layout walks, those of sparse components among them.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

#define UNITS 25

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// The packet's section of `kind` for `type` (any type's, for -1): its count, its rows and its values
static const uint8_t *section(const uint8_t *p, const uint32_t size, const uint32_t kind, const int32_t type, uint32_t *count,
                              const uint8_t **rows)
{
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return NULL;
        const uint32_t k = u32_at(p, at), t = u32_at(p, at + 4), n = u32_at(p, at + 8), bytes = u32_at(p, at + 16);
        const uint8_t *data = p + at + PURR_PACKET_SECTION;
        if (k == kind && (type < 0 || (int32_t)t == type)) {
            *count = n;
            *rows = data;
            return data + ((n * 4u + 7u) & ~7u);
        }
        at += PURR_PACKET_SECTION + bytes;
    }
    return NULL;
}

// What a packet has: each unit's place among its entities and where it is (-1 for a unit it hasn't), and whether
// everything else of it is as the game has it. `gone` are the two the game destroys at tick 20, or none yet.
static bool packet_whole(const uint8_t *p, const uint32_t size, const bool gone, float x[UNITS])
{
    const uint32_t units = gone ? UNITS - 2u : UNITS;
    const uint32_t entities = u32_at(p, 36);
    bool ok = entities == units + 1u; // ...and Main's scene
    int64_t place[UNITS];
    for (int i = 0; i < UNITS; i++) {
        place[i] = -1;
        x[i] = -1.0f;
    }
    uint32_t count = 0;
    const uint8_t *rows = NULL;
    // Unit: every unit once, each at an entity's place of its own
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, type_named("Unit"), &count, &rows);
    ok = ok && values != NULL && count == units;
    for (uint32_t k = 0; ok && k < count; k++) {
        Unit unit;
        memcpy(&unit, values + (size_t)k * sizeof unit, sizeof unit);
        ok = unit.id >= 0 && unit.id < UNITS && place[unit.id] < 0 && u32_at(rows, k * 4u) < entities;
        if (!ok) break;
        place[unit.id] = u32_at(rows, k * 4u);
        const uint32_t flags = u32_at(p, PURR_PACKET_HEADER + (uint32_t)place[unit.id] * PURR_PACKET_ENTITY + 16u);
        ok = ((flags & 2u) != 0) == (unit.id == 0);
        x[unit.id] = unit.position.x;
        for (int other = 0; other < UNITS; other++) ok = ok && (other == unit.id || place[other] != place[unit.id]);
    }
    for (int i = 0; ok && i < UNITS; i++) ok = (place[i] < 0) == (gone && (i == 4 || i == 18));
    // Its local field, a section of its own: a row for each unit, at the unit's place, with its default
    const uint8_t *local_rows = NULL;
    const uint8_t *locals = section(p, size, PURR_PACKET_COMPONENT_LOCAL, -1, &count, &local_rows);
    ok = ok && locals != NULL && count == units;
    for (uint32_t k = 0; ok && k < count; k++) {
        Unit_local shown;
        memcpy(&shown, locals + (size_t)k * sizeof shown, sizeof shown);
        ok = shown.shown == 7 && u32_at(local_rows, k * 4u) == u32_at(rows, k * 4u);
    }
    // Marked: every third unit that's there, its row at that unit's place
    const uint8_t *marked_rows = NULL;
    const uint8_t *marked = section(p, size, PURR_PACKET_COMPONENT, type_named("Marked"), &count, &marked_rows);
    ok = ok && marked != NULL && count == (gone ? 8u : 9u);
    bool seen[UNITS] = {false};
    for (uint32_t k = 0; ok && k < count; k++) {
        Marked mark;
        memcpy(&mark, marked + (size_t)k * sizeof mark, sizeof mark);
        const int id = mark.stamp / 10;
        ok = mark.stamp % 30 == 0 && id >= 0 && id < UNITS && !seen[id] && place[id] == (int64_t)u32_at(marked_rows, k * 4u);
        if (ok) seen[id] = true;
    }
    // A kind's tag: its units and no others
    const uint8_t *tag_rows = NULL;
    ok = ok && section(p, size, PURR_PACKET_COMPONENT, type_named("K4"), &count, &tag_rows) != NULL && count == (gone ? 1u : 2u);
    for (uint32_t k = 0; ok && k < count; k++) {
        const uint32_t at = u32_at(tag_rows, k * 4u);
        ok = at == (uint32_t)place[24] || (!gone && at == (uint32_t)place[4]);
    }
    ok = ok && section(p, size, PURR_PACKET_COMPONENT, type_named("K18"), &count, &tag_rows) != NULL && count == (gone ? 0u : 1u);
    return ok;
}

PURR_TEST(embed_view_has_every_kind_of_many)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    for (int i = 0; i < 20; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f); // Ten ticks
    uint32_t size = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
    float x[UNITS], later[UNITS];
    PURR_CHECK(packet_whole(p, size, false, x));
    // Blended as views see them: every unit is where the others are, some ticks to the right, and further a frame on
    for (int i = 0; i < UNITS; i++) PURR_CHECK(x[i] == x[0] && x[i] > 5.0f && x[i] < 12.0f);
    purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
    PURR_CHECK(packet_whole(p, size, false, later));
    for (int i = 0; i < UNITS; i++) PURR_CHECK(later[i] == later[0] && later[i] > x[i]);
    // Past tick 20, two are gone, each leaving a hole in its kind's rows
    for (int i = 0; i < 40; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
    PURR_REQUIRE(packet_whole(p, size, true, later));

    // One target with an Owner and one without. Unselected units only change on the full walk.
    purr_entity targets[2] = {0};
    for (int pass = 0; pass <= 2; pass++) {
        if (pass) {
            PURR_REQUIRE(purr_embed_late_views(e, pass == 1 ? targets : NULL, pass == 1 ? 2 : 0, true));
            p = purr_embed_view(e, &size);
        }
        const uint8_t *rows, *local_rows;
        uint32_t count, local_count;
        const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, type_named("Unit"), &count, &rows);
        const uint8_t *locals = section(p, size, PURR_PACKET_COMPONENT_LOCAL, -1, &local_count, &local_rows);
        PURR_REQUIRE(values && locals && count == UNITS - 2 && count == local_count);
        for (uint32_t k = 0; k < count; k++) {
            Unit unit;
            Unit_local shown;
            memcpy(&unit, values + k * sizeof unit, sizeof unit);
            memcpy(&shown, locals + k * sizeof shown, sizeof shown);
            const uint32_t place = u32_at(rows, k * 4u);
            PURR_REQUIRE(place < u32_at(p, 36) && place == u32_at(local_rows, k * 4u));
            const bool targeted = unit.id == 0 || unit.id == 17;
            if (!pass && targeted) memcpy(&targets[unit.id != 0], p + PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY, sizeof(purr_entity));
            const int edits = (pass && targeted) + (pass == 2);
            PURR_CHECK(shown.shown == 7 + edits * (unit.id + 1));
        }
    }
    purr_embed_destroy(e);
}

// Sparse components' sections, whose rows are found by who has one. One that is blended (Trail) is between where it was
// a tick ago and where it is, but where its entity had none then; and one that isn't (Marked) says it is the last
// packet's, by its stamp, until the packet's entities or the marks are others.
PURR_TEST(embed_view_has_sparse_components_as_they_come_and_stand)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    int given = 0, together = 0, stood = 0, kept = 0;
    float last = 0.0f;
    uint32_t stamp = 0, there = 0;
    for (int f = 0; f < 80; f++) {
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        uint32_t size = 0, count = 0, units = 0, marks = 0;
        const uint8_t *p = purr_embed_view(e, &size), *rows = NULL, *unit_rows = NULL, *mark_rows = NULL;
        PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
        const uint8_t *trails = section(p, size, PURR_PACKET_COMPONENT, type_named("Trail"), &count, &rows);
        const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, type_named("Unit"), &units, &unit_rows);
        if (section(p, size, PURR_PACKET_COMPONENT, type_named("Marked"), &marks, &mark_rows)) {
            const uint32_t said = u32_at(mark_rows - PURR_PACKET_SECTION, 20), entities = u32_at(p, 44);
            PURR_CHECK(said != 0 && (said == stamp) == (entities == there));
            kept += said == stamp;
            stamp = said;
            there = entities;
        }
        if (!trails || !count) {
            PURR_CHECK(!given);
            continue;
        }
        PURR_REQUIRE(values != NULL && count == marks);
        float unit_x = -1.0f, x = -1.0f;
        for (uint32_t k = 0; k < count; k++) {
            Trail trail;
            memcpy(&trail, trails + (size_t)k * sizeof trail, sizeof trail);
            PURR_REQUIRE(trail.id % 3 == 0 && (k == 0 || trail.at.x == x));
            x = trail.at.x;
            for (uint32_t u = 0; u < units; u++) { // Its unit's row, by the entity's place
                Unit unit;
                memcpy(&unit, values + (size_t)u * sizeof unit, sizeof unit);
                if (u32_at(unit_rows, u * 4u) != u32_at(rows, k * 4u)) continue;
                PURR_REQUIRE(unit.id == trail.id);
                unit_x = unit.position.x;
            }
        }
        if (!together && x != unit_x) { // The tick it was given: where it is, not on its way there from nowhere
            PURR_CHECK(x > unit_x && x - unit_x <= 1.0f && (!given || x == last));
            given++;
        } else if (x == unit_x) {
            PURR_CHECK(!stood);
            together++;
        } else { // Past tick 24, where the last left it
            PURR_CHECK(x == 24.0f && unit_x > x);
            stood++;
        }
        last = x;
    }
    PURR_CHECK(given > 0 && together > 20 && stood > 20 && kept > 60);
    purr_embed_destroy(e);
}
