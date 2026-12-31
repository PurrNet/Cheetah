#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

static purr_world w;
static purr_views views;

// The game's layout, but for a field that was called something else: a map's entries that have one are made again
static bool with_another_name(purr_layout *old, purr_layout_type *types, purr_layout_field fields[2])
{
    const uint32_t all = purr_layout_types_all(&purr_game_layout);
    memcpy(types, purr_game_layout.types, all * sizeof *types);
    *old = purr_game_layout;
    old->types = types;
    for (uint32_t t = 0; t < all; t++) {
        if (strcmp(types[t].name, "Note") != 0 || types[t].field_count != 2u) continue;
        memcpy(fields, types[t].fields, 2u * sizeof *fields);
        fields[1].name = "before";
        types[t].fields = fields;
        return true;
    }
    return false;
}

// This machine's state, from a build with that layout, into `to`. Whether it was taken
static bool carried(purr_local *to, const purr_local *from)
{
    const uint32_t size = purr_local_pack(from, NULL, 0), match_size = purr_world_pack(&w, NULL, 0);
    uint8_t *const bytes = malloc(size), *const match = malloc(match_size);
    purr_layout_type *const types = malloc(purr_layout_types_all(&purr_game_layout) * sizeof *types);
    purr_layout_field fields[2];
    purr_layout old;
    void *made = NULL;
    uint32_t made_size = 0;
    purr_migration m = {0};
    const bool ok = bytes && match && types && purr_local_pack(from, bytes, size) == size && purr_world_pack(&w, match, match_size) == match_size
        && with_another_name(&old, types, fields) && purr_migrate_local(&old, bytes, size, match, match_size, &purr_game_layout, &made, &made_size, &m)
        && purr_local_unpack(to, made, made_size);
    free(made);
    free(types);
    free(match);
    free(bytes);
    return ok;
}

static void look(purr_local *l) { purr_frame(&w, &w, 1.0f, NULL, NULL, 1.0f, l, &views); }

PURR_TEST(keys_that_are_the_matchs_carried_to_another_build)
{
    static purr_local l, to;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_local_init(&l);
    purr_local_init(&to);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&w);
        look(&l);
    }
    PURR_CHECK(l.Seen.box == 100 && l.Seen.tag == 200 && l.Seen.gone == 300 && l.Seen.count == 3);
    PURR_REQUIRE(carried(&to, &l));
    look(&to);
    PURR_CHECK(to.Seen.box == 100 && to.Seen.tag == 200 && to.Seen.gone == 300 && to.Seen.count == 3);
    purr_local_free(&to);
    // One that's damaged: it doesn't say which the gone one was, nor any other of the type that's last. Whether it's taken or
    // not, what's looked up is in the build's own stores, and the rest is as it was
    purr_local_init(&to);
    for (uint32_t s = 1; s < 3u; s++) for (uint32_t i = 0; i < l.purr_stores[s].lent_room; i++) l.purr_stores[s].lent[i].refs = 0u;
    if (carried(&to, &l)) {
        look(&to);
        PURR_CHECK(to.Seen.box == 100 && to.Seen.gone == 0);
    }
    purr_local_free(&to);
    purr_local_free(&l);
    purr_world_free(&w);
}
