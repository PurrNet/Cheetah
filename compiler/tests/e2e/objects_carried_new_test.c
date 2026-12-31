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

// Each place that names an object is counted by it
static bool every_name_counts(const purr_world *w)
{
    purr_intake_counts counts;
    return purr_world_intake(w, &counts) && counts.out == counts.named + counts.waiting;
}

// A match carried to a build with fields the old one had not, which start as they're declared: with what a constant's object has, with
// an object of the constant, one for all of the places a value has it in, with a new one, or with none
PURR_TEST(new_fields_have_their_objects)
{
    static purr_world w, to;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    PURR_CHECK(w.Fresh.seen == 3 + 30 + 600 + 3000 && !w.Fresh.spare.ok); // (All but those it was given none of)
    const uint32_t all = purr_layout_types_all(&purr_game_layout);
    purr_layout_type *types = malloc(all * sizeof *types);
    static purr_layout_field fields[2][16];
    PURR_REQUIRE(types != NULL);
    memcpy(types, purr_game_layout.types, all * sizeof *types);
    uint32_t renamed = 0u;
    for (uint32_t t = 0; t < all; t++) {
        const bool slot = strcmp(types[t].name, "Slot") == 0;
        if (!slot && strcmp(types[t].name, "Fresh") != 0) continue;
        PURR_REQUIRE(types[t].field_count <= 16u);
        memcpy(fields[slot], types[t].fields, types[t].field_count * sizeof *types[t].fields);
        for (uint32_t i = 0; i < types[t].field_count; i++) {
            const char *name = fields[slot][i].name;
            if (strcmp(name, "number") != 0 && strcmp(name, "slot") != 0 && strcmp(name, "slots") != 0) fields[slot][i].name = "before";
        }
        types[t].fields = fields[slot];
        renamed++;
    }
    PURR_REQUIRE(renamed == 2u);
    purr_layout old = purr_game_layout;
    old.types = types;
    PURR_REQUIRE(carried(&to, &w, &old));
    free(types);
    const Fresh *const f = &to.Fresh;
    PURR_CHECK(f->slot.own.id != 0u && f->slot.own.id == f->slot.again.id && f->slot.own.id == f->prize.id);
    PURR_CHECK(every_name_counts(&to));
    purr_world_tick(&to);
    PURR_CHECK(to.Fresh.seen == 4 + 30 + 900 + 3000);
    PURR_CHECK(every_name_counts(&to));
}
