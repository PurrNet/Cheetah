#include "game.h"
#include "purr_test.h"

#include <string.h>

static purr_world world;

PURR_TEST(enum_shorthand_uses_expected_types)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Shorthand.weapon == Weapon_Bow);
    purr_world_tick(&world);
    PURR_CHECK(world.Shorthand.weapon == Weapon_Sword);
    PURR_CHECK(world.Shorthand.checks == 39);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(enums_have_their_values)
{
    PURR_CHECK(Phase_Warmup == 0);
    PURR_CHECK(Phase_Playing == 5);
    PURR_CHECK(Phase_Over == 6); // One more than the member before it
    PURR_CHECK(Weapon_Bow == 1);
    // Worked out from an enum declared after them, which is numbered first
    PURR_CHECK(Behind_Second == 7 && Behind_Third == 9 && Ahead_First == 8 && Ahead_Next == 9);
    PURR_CHECK(sizeof(world.Sized.cells.at) / sizeof(world.Sized.cells.at[0]) == 7);
    PURR_CHECK(sizeof(world.Sized.fewer.at) / sizeof(world.Sized.fewer.at[0]) == 3);
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Match.phase == Phase_Warmup);
    PURR_CHECK(world.Match.loadout.primary == Weapon_Bow); // The struct's default
}

PURR_TEST(enums_switch_between_phases)
{
    purr_world_init(&world, 1.0f);
    purr_world_set_server_input(&world, (Controls){.weapon = Weapon_Bow});
    ticks(2);
    PURR_CHECK(world.Match.phase == Phase_Playing);
    PURR_CHECK(world.Match.phaseValue == 5);
    ticks(3);
    // Points for ticks 2, 3 and 4: 0, 10 and 1.
    PURR_CHECK(world.Match.score == 11);
    PURR_CHECK(world.Match.phase == Phase_Over);
    PURR_CHECK(world.Match.phaseValue == 6);
    ticks(1);
    PURR_CHECK(world.Match.phase == Phase_Over); // default: nothing happens
}

PURR_TEST(enums_from_other_machines_are_repaired)
{
    purr_world_init(&world, 1.0f);
    purr_world_set_server_input(&world, (Controls){.weapon = 7});
    ticks(1);
    PURR_CHECK(world.Match.loadout.primary == Weapon_Sword); // 7 isn't a Weapon, so it's the default
    purr_world_set_server_input(&world, (Controls){.weapon = Weapon_Bow});
    ticks(1);
    PURR_CHECK(world.Match.loadout.primary == Weapon_Bow);
}

PURR_TEST(enums_convert_from_their_numbers)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Picks.spare == Weapon_Bow); // A constant, Weapon(1)
    ticks(1);
    PURR_CHECK(world.Picks.rolled == Weapon_Sword);
    PURR_CHECK(world.Picks.small == Weapon_Bow);
    PURR_CHECK(world.Picks.voxel == Voxel_Stone);
    PURR_CHECK(world.Picks.cases == 1); // case Weapon(0)
    ticks(1);
    PURR_CHECK(world.Picks.rolled == Weapon_Bow);
    PURR_CHECK(world.Picks.voxel == Voxel_Water);
    PURR_CHECK(world.Picks.cases == 11); // case SPARE
}

// As C#'s cast: a number none of the members has is that value.
PURR_TEST(enums_keep_numbers_no_member_has)
{
    purr_world_init(&world, 1.0f);
    ticks(1);
    PURR_CHECK(world.Picks.odd == 3);
    PURR_CHECK(world.Picks.oddValue == 3);
    PURR_CHECK(world.Picks.oddCase == 2); // A switch's default
    // In text, a member's name, and the number where there's none
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Picks.shown)), "Playing 3 Stone 255") == 0);
}

PURR_TEST(enums_count_members_and_wrap)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Picks.members == 3);
    PURR_CHECK(world.Picks.aliases == 4); // Sparse, negative and aliased values; Count is a member too
    PURR_CHECK(world.Picks.forwardCount == 2);
    PURR_CHECK(Later_A == 4 && Later_B == 5);
    ticks(1);
    PURR_CHECK(world.Picks.direction == Direction_East);
    PURR_CHECK(world.Picks.counts.at[3] == 5);
    PURR_CHECK(world.Picks.countedCase == 1 && world.Picks.builtinCount == 3); // Rollback, Delay, Owned
    ticks(3);
    PURR_CHECK(world.Picks.direction == Direction_North);
}

PURR_TEST(enums_order_by_their_numbers)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Ordering.inOrder);
    ticks(3); // Playing by now, whichever of Advance and Order runs first
    PURR_CHECK(world.Ordering.before == 2);      // Warmup and Playing come before Over
    PURR_CHECK(world.Ordering.smallOrder);       // Voxel(-1) is 255, past Water; Voxel(256) is Air
    PURR_CHECK(world.Ordering.shorthand);        // .Warmup and .Over take match.phase's enum
    PURR_CHECK(world.Ordering.shorthandCount == 1);
}

PURR_TEST(enum_values_are_every_member_in_order)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Ordering.all.at[0] == Direction_North && world.Ordering.all.at[1] == Direction_East
               && world.Ordering.all.at[2] == Direction_South && world.Ordering.all.at[3] == Direction_West);
    PURR_CHECK(world.Ordering.counted == 3);
    ticks(1);
    PURR_CHECK(world.Ordering.phases == 11);
    PURR_CHECK(world.Ordering.order == 123);
    PURR_CHECK(world.Ordering.aliases == 130); // An alias is at its own place: Count() of them
    PURR_CHECK(world.Ordering.sameSeen == 2);  // First and Same have one number
    PURR_CHECK(world.Ordering.lastValue == Phase_Over);
    PURR_CHECK(world.Ordering.voxelSum == 3);
}

// A byte's and a ushort's enums keep a number's low bits, as byte(x) does.
PURR_TEST(enums_stored_small_keep_low_bits)
{
    PURR_CHECK(sizeof(Voxel) == 1 && sizeof(Tile) == 2);
    purr_world_init(&world, 1.0f);
    ticks(1);
    PURR_CHECK(world.Picks.wrapped == Voxel_Water); // 258: 2
    PURR_CHECK(world.Picks.tile == Tile_Rock);      // 65537: 1
    PURR_CHECK(world.Picks.wrappedConstant == 2);
    ticks(1);
    PURR_CHECK(world.Picks.wrapped == 3);           // 259: 3, which is no member
    PURR_CHECK(world.Picks.tile == Tile_Grass);     // 65536: 0
}
