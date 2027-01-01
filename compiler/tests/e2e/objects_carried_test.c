#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/intake.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

// A build with the game's own layout takes over the match of one that had `old`: `to` is it
static bool carried(purr_world *to, const purr_world *from, const purr_layout *old)
{
    const uint32_t size = purr_world_pack(from, NULL, 0);
    uint8_t *bytes = malloc(size);
    if (!bytes || purr_world_pack(from, bytes, size) != size) return false;
    void *made = NULL;
    uint32_t made_size = 0;
    purr_migration m = {0};
    bool ok = purr_migrate_world(old, &old->match, bytes, size, &purr_game_layout, &purr_game_layout.match, &made, &made_size, &m);
    if (!ok) printf("    %s\n", m.failed);
    purr_world_init(to, 1.0f / 60.0f);
    ok = ok && purr_world_unpack(to, made, made_size);
    free(made);
    free(bytes);
    return ok;
}

// Every place has the object it had: two of them the same one, with fields or none
static bool same_places(const purr_world *w)
{
    const Board *const b = &w->Board;
    if (b->a.id == 0u || b->a.id != b->b.id || b->first.id == 0u || b->first.id != b->second.id) return false;
    purr_intake_counts counts;
    return purr_world_intake(w, &counts) && counts.out == counts.named + counts.waiting;
}

PURR_TEST(objects_carried_to_a_build_of_the_same_layout)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 40; i++) purr_world_tick(&w);
    PURR_CHECK(w.Board.seen == (40 + 40) * 1000 + 41 && w.Board.tokensSeen == 70 && same_places(&w));
    uint32_t size = 0u;
    void *bytes = purr_layout_pack(&purr_game_layout, &size);
    const purr_layout *old = purr_layout_unpack(bytes, size); // As a file has it: another layout, that says the same
    PURR_REQUIRE(old != NULL && carried(&to, &w, old));
    free(bytes);
    PURR_CHECK(purr_world_hash(&to) == purr_world_hash(&w) && same_places(&to));
    for (int i = 0; i < 40; i++) {
        purr_world_tick(&w);
        purr_world_tick(&to);
        PURR_CHECK(purr_world_hash(&to) == purr_world_hash(&w));
    }
    PURR_CHECK(to.Board.seen == (40 + 80) * 1000 + 81 && to.Board.tokensSeen == 70 && same_places(&to));
}

// ...and to one where a class has a field the old one had not: each object has its default once, however many name it
// The layout of a build whose Pack had no `gold`: what's in its place has a name this one doesn't know. In `types` and `fields`
static purr_layout without_gold(purr_layout_type *types, purr_layout_field fields[8])
{
    const uint32_t all = purr_layout_types_all(&purr_game_layout);
    memcpy(types, purr_game_layout.types, all * sizeof *types);
    uint32_t renamed = 0u;
    for (uint32_t t = purr_game_layout.type_count; t < all; t++) { // (What an object has is a type past the count)
        if (types[t].field_count > 8u || !types[t].field_count || strcmp(types[t].fields[0].name, "gold") != 0) continue;
        memcpy(fields, types[t].fields, types[t].field_count * sizeof *fields);
        fields[0].name = "silver";
        types[t].fields = fields;
        renamed++;
    }
    PURR_CHECK(renamed == 1u);
    purr_layout old = purr_game_layout;
    old.types = types;
    return old;
}

PURR_TEST(objects_carried_to_a_build_with_another_field)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    purr_layout_type *types = malloc(purr_layout_types_all(&purr_game_layout) * sizeof *types);
    purr_layout_field fields[8];
    PURR_REQUIRE(types != NULL);
    const purr_layout old = without_gold(types, fields);
    PURR_REQUIRE(carried(&to, &w, &old));
    free(types);
    PURR_CHECK(same_places(&to) && to.Board.a.id == w.Board.a.id && to.Board.first.id == w.Board.first.id);
    purr_world_tick(&to);
    PURR_CHECK(to.Board.seen == (3 + 1) * 1000 + 12 && to.Board.tokensSeen == 70 && same_places(&to));
}

// A match whose bytes say something else in one place: it's taken over with that, or refused with the reason
PURR_TEST(objects_of_a_damaged_match)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    purr_layout_type *types = malloc(purr_layout_types_all(&purr_game_layout) * sizeof *types);
    purr_layout_field fields[8];
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(types != NULL && bytes != NULL);
    const purr_layout old = without_gold(types, fields);
    PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
    purr_world_init(&to, 1.0f / 60.0f);
    uint32_t objects = 0u, world = 0u, taken = 0u;
    static const uint32_t changes[] = {1u, UINT32_C(0xffffffff), UINT32_C(0x40000000)};
    for (uint32_t at = 0; at + 4u <= size; at += 4u) {
        for (int k = 0; k < 3; k++) {
            uint32_t was, now;
            memcpy(&was, bytes + at, 4u);
            now = was + changes[k];
            memcpy(bytes + at, &now, 4u);
            void *made = NULL;
            uint32_t made_size = 0;
            purr_migration m = {0};
            if (purr_migrate_world(&old, &old.match, bytes, size, &purr_game_layout, &purr_game_layout.match, &made, &made_size, &m)) {
                (void)purr_world_unpack(&to, made, made_size);
                taken++;
            } else {
                const bool first = strcmp(m.failed, "what its objects, lists, maps and grids hold isn't valid") == 0;
                const bool other = strcmp(m.failed, "its data isn't a valid world of the old build") == 0
                    || strcmp(m.failed, "it had changes waiting to be applied") == 0;
                PURR_CHECK(first || other);
                objects += first;
                world += other;
            }
            free(made);
            memcpy(bytes + at, &was, 4u);
        }
    }
    PURR_CHECK(taken && objects && world);
    free(bytes);
    free(types);
}
