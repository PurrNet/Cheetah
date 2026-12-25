// Data rows (data_rows.purr), and the same game written by hand (data_rows_twin.purr), which this file tests too:
// each game's systems read the rows' fields into components, spawn the rows' prefabs and go through a list of rows,
// and both worlds hash as DATA_ROWS_HASH says, tick by tick, on every machine, whichever way the game is written.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static Slot slot_at(const uint32_t index)
{
    return purr_get_Slot(&world, purr_entity_in_slot(&world.entities, index));
}

static bool says(const purr_text text, const char *want)
{
    const purr_str s = purr_text_read(&world.heap, text);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

PURR_TEST(data_rows_are_read)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Slot sword = slot_at(1), wood = slot_at(2), axe = slot_at(3), none = slot_at(4);
    PURR_CHECK(sword.item == Item_Sword && wood.item == Item_Wood && axe.item == Item_Axe && none.item == 0);
    // A row's own values, its fields' defaults, and its struct's
    PURR_CHECK(sword.stack == 1 && sword.weight == 1.5f && sword.attack == 7 && sword.defense == 2 && !sword.stackable);
    PURR_CHECK(wood.stack == 99 && wood.weight == 1.5f && wood.attack == 0 && wood.defense == 2 && wood.stackable);
    PURR_CHECK(axe.stack == 1 && axe.weight == 3.25f && axe.attack == 4 && axe.defense == 5 && axe.stackable);
    // An array, a list of structs that name rows, a list of text, another row
    PURR_CHECK(sword.cost == 3 && axe.cost == 0);
    PURR_CHECK(sword.parts == 2 * 99 + 1 && wood.parts == 0);
    PURR_CHECK(wood.tagChars == 8 && sword.tagChars == 0);
    PURR_CHECK(sword.upgradeStack == 1 && wood.upgradeStack == -1);
    // A switch on the row, the row's name as text
    PURR_CHECK(sword.worth == 10 && axe.worth == 6 && wood.worth == 3 && none.worth == 0);
    PURR_CHECK(says(sword.name, "Sword") && says(sword.said, "Sword") && says(wood.name, "Wood") && says(axe.said, "Axe"));
    // No row: each field's type's default, a struct's its own defaults
    PURR_CHECK(none.stack == 0 && none.weight == 0.0f && none.attack == 0 && none.defense == 2 && !none.stackable);
    PURR_CHECK(none.cost == 0 && none.parts == 0 && none.tagChars == 0 && none.upgradeStack == -1);
    PURR_CHECK(says(none.name, "") && says(none.said, ""));
    // The rows' prefabs, each spawned once: a Crate for the Wood, a Chest for the Axe
    int pickups = 0;
    int worth = 0;
    for (uint32_t i = 1; i < 16; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Pickup(&world, e)) continue;
        pickups++;
        worth += purr_get_Pickup(&world, e).worth;
    }
    PURR_CHECK(pickups == 2 && worth == 5 + 9);
    // A list of rows gone through twice: rarity, none, the best by a field of a struct
    PURR_CHECK(world.Tally.ticks == 2 && world.Tally.rare == 6 && world.Tally.nones == 2 && world.Tally.best == Item_Sword);
    // Item.Count() and Item.Values() are the rows, without none: Wood's 99, Sword's 1, Axe's 1
    PURR_CHECK(world.Tally.rows == 3 && world.Tally.rowStacks == 99 + 1 + 1);
    purr_world_free(&world);
}

PURR_TEST(data_rows_hash_as_written_by_hand)
{
    purr_world_init(&world, 1.0f / 60.0f);
    uint64_t hash = 0;
    for (int tick = 0; tick < 4; tick++) {
        purr_world_tick(&world);
        hash = hash * 31u + purr_world_hash(&world);
    }
    printf("    hash: %lluull\n", (unsigned long long)hash);
    PURR_CHECK(hash == DATA_ROWS_HASH);
    purr_world_free(&world);
}
