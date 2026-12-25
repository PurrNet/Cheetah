// Flags enums (flags.purr): a value is any of its members together. An input carries one each tick and a command
// another, and the game's code joins, flips and tests them. What arrives from another machine with a bit that no
// member has is held to the members' bits before the game's code has it.

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static uint32_t sequence;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    sequence = 0;
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
}

static const char *said(void)
{
    return purr_str_c(purr_text_read(&world.heap, world.Seen.said));
}

// A tick with these numbers as the input's two flags, as they'd arrive
static void tick(const int32_t held, const uint8_t mask)
{
    purr_world_set_server_input(&world, (Pad){.held = (Sides)held, .mask = (Mask)mask});
    purr_world_tick(&world);
}

// A Choose with these numbers as its two values, as the bytes a client sends: the command's number and the entity
// it's for, then the Sides as an int goes and the Mask in its byte
static void choose(const int32_t sides, const uint32_t mask)
{
    // The bytes the game's own code makes for Choose(Left | Top), for the number they start with
    local.UI.send = true;
    local.UI.sides = (Sides)(Sides_Left | Sides_Top);
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
    uint32_t made = 0;
    const uint8_t *data = purr_local_command(&local, 0, &made);
    PURR_REQUIRE(data && made >= 2 && made <= PURR_COMMAND_BYTES);
    uint8_t bytes[PURR_COMMAND_BYTES] = {0}, own[PURR_COMMAND_BYTES] = {0};
    memcpy(bytes, data, made);
    memcpy(own, data, made);
    purr_local_command_sent(&local, 0);
    const uint32_t head = 2u + (uint32_t)sizeof(purr_entity);
    memset(bytes + head, 0, PURR_COMMAND_BYTES - head);
    purr_bits b = {bytes, PURR_COMMAND_BYTES, head * 8u, false};
    purr_bits_put_varint(&b, purr_zigzag(sides));
    purr_bits_put(&b, mask, 8);
    const uint32_t size = purr_bits_end(&b);
    // (Written with the game's own values, they are the game's own bytes: the mask it left out is Mask.B)
    if (sides == (Sides_Left | Sides_Top) && mask == Mask_B) PURR_CHECK(size == made && memcmp(bytes, own, made) == 0);
    PURR_REQUIRE(purr_game_api.check_command(bytes, size, NULL));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, ++sequence, bytes, size));
    purr_world_tick(&world);
}

// A member with no value is the next bit no member before it has, and one with a value is that value
PURR_TEST(flags_members_are_bits)
{
    PURR_CHECK(Sides_Left == 1 && Sides_Right == 2 && Sides_Top == 4 && Sides_Bottom == 8);
    PURR_CHECK(Mask_None == 0 && Mask_A == 1 && Mask_B == 2 && Mask_C == 8 && Mask_All == 11 && Mask_D == 16);
    PURR_CHECK(Wide_Low == 1 && Wide_High == 0x8000);
    PURR_CHECK(sizeof(Sides) == 4 && sizeof(Mask) == 1 && sizeof(Wide) == 2);
    start();
    tick(0, Mask_A);
    // WALLS is 3, ~WALLS is the other members and never a bit no member has, and Mask(0xFF) is every bit Mask's have
    PURR_CHECK(world.Seen.constants == 3 * 1000 + 12 * 100 + 27);
    PURR_CHECK(world.Seen.wide == Wide_High); // (Low | High) & ~Low, in a ushort
    // ...and so are the numbers the compiler works out for a `case`: ~WALLS is 12 there too, and Sides(0x25) is 5
    tick(Sides_Top | Sides_Bottom, Mask_A);
    PURR_CHECK(world.Seen.others == 1 && world.Seen.fives == 0 && world.Seen.walled == 0);
    tick(Sides_Left | Sides_Top, Mask_A);
    PURR_CHECK(world.Seen.others == 1 && world.Seen.fives == 1 && world.Seen.walled == 0);
    finish();
}

// A number that no members make up, which the language never makes and a game's C can: text is the number, with
// nothing read past the members' names
PURR_TEST(flags_text_of_a_number_no_members_make_is_the_number)
{
    start();
    static const int32_t odd[] = {64, 1 | 64, INT32_MIN | 1, -1, 0x7FFFFFF0};
    static const char *const text[] = {"64", "65", "-2147483647", "-1", "2147483632"};
    for (size_t i = 0; i < sizeof odd / sizeof odd[0]; i++) {
        world.Seen.ever = (Sides)odd[i];
        tick(0, Mask_A);
        PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.everSaid)), text[i]) == 0);
    }
    world.Seen.ever = (Sides)0;
    tick(0, Mask_A);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.everSaid)), "0") == 0); // No member is 0
    tick(Sides_Left | Sides_Bottom, Mask_A);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.everSaid)), "Left, Bottom") == 0);
    finish();
}

// A grid's cells read from bytes are held to their members' bits too, in a byte and in an int
PURR_TEST(flags_past_the_union_in_a_grids_bytes_are_dropped)
{
    start();
    tick(0, Mask_A);
    PURR_CHECK(world.Seen.cells == 27 * 10000 + 1 * 100 + 2 * 10 + 0); // 0xFF, 5, B and a cell nothing was written to
    PURR_CHECK(world.Seen.wideCells == 5 * 100 + 13);                  // 5 is Left | Top; -3 is all of them but Right
    finish();
}

// ...and so is a number read from JSON, where a value is one member's name or the number of several
PURR_TEST(flags_in_json_are_a_name_or_a_number)
{
    start();
    tick(Sides_Top, Mask_A);
    PURR_CHECK(world.Seen.json == 5 * 100 + 4); // 21 without its 16, and "Top"
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.written)), "{\"value\":\"Top\"}") == 0);
    tick(Sides_Top | Sides_Left, Mask_A);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.written)), "{\"value\":5}") == 0);
    finish();
}

PURR_TEST(flags_through_an_input)
{
    start();
    tick(0, Mask_A); // No side held: the zero value, which is `default` and no member of Sides
    PURR_CHECK(world.Seen.held == 0 && world.Seen.none && !world.Seen.left && !world.Seen.walls && !world.Seen.anyWall);
    PURR_CHECK(world.Seen.missing == 15 && world.Seen.both == 0 && world.Seen.number == 0 && world.Seen.fromNumber == 0);
    PURR_CHECK(strcmp(said(), "0 / A") == 0);
    PURR_CHECK(purr_list_count(world.Seen.history) == 0);

    tick(Sides_Left | Sides_Top, Mask_All);
    PURR_CHECK(world.Seen.held == 5 && !world.Seen.none && world.Seen.left && !world.Seen.walls && world.Seen.anyWall);
    PURR_CHECK(world.Seen.missing == (Sides_Right | Sides_Bottom) && world.Seen.both == Sides_Left);
    PURR_CHECK(world.Seen.number == 5 && world.Seen.fromNumber == 5); // 5 + 16 has a bit no member has, which is dropped
    PURR_CHECK(world.Seen.ever == 5 && world.Seen.flipped == 5 && world.Seen.walled == 0);
    PURR_CHECK(world.Seen.flags == 5 && world.Seen.plain == Plain_Two); // 5 > 3: ordered by their numbers
    PURR_CHECK(world.Seen.leftAndTop);
    PURR_CHECK(strcmp(said(), "Left, Top / All") == 0);

    tick(Sides_Left | Sides_Right, Mask_All | Mask_D);
    PURR_CHECK(world.Seen.held == 3 && world.Seen.left && world.Seen.walls && world.Seen.anyWall && world.Seen.both == 3);
    PURR_CHECK(world.Seen.missing == (Sides_Top | Sides_Bottom));
    PURR_CHECK(world.Seen.ever == 7 && world.Seen.flipped == (5 ^ 3) && world.Seen.walled == 1); // case WALLS:
    PURR_CHECK(!world.Seen.leftAndTop);
    PURR_CHECK(strcmp(said(), "Left, Right / All, D") == 0);

    tick(Sides_Bottom, Mask_A | Mask_B);
    PURR_CHECK(world.Seen.held == 8 && !world.Seen.left && !world.Seen.walls && !world.Seen.anyWall && world.Seen.both == 0);
    PURR_CHECK(world.Seen.ever == 15 && world.Seen.flipped == (5 ^ 3 ^ 8) && world.Seen.walled == 1);
    PURR_CHECK(strcmp(said(), "Bottom / A, B") == 0);

    tick(15, Mask_None);
    PURR_CHECK(world.Seen.held == 15 && world.Seen.missing == 0 && world.Seen.walls);
    PURR_CHECK(strcmp(said(), "Left, Right, Top, Bottom / None") == 0);

    // What was held each tick, as a list keeps it
    PURR_REQUIRE(purr_list_count(world.Seen.history) == 4);
    static const int32_t held[] = {5, 3, 8, 15};
    for (uint32_t i = 0; i < 4; i++) {
        const int32_t *kept = purr_list_read(&world.heap, world.Seen.history, i, sizeof(int32_t));
        PURR_CHECK(kept && *kept == held[i]);
    }
    finish();
}

// An input from another machine with bits that no member has: they're gone before the game's code has it, and the
// members it does have stay
PURR_TEST(flags_past_the_union_in_an_input_are_dropped)
{
    start();
    static const int32_t wrong[] = {16, 5 | 16, 0x7FFFFFF0 | 3, -1, INT32_MIN, INT32_MIN | 8, 0x40000000};
    static const int32_t kept[] = {0, 5, 3, 15, 0, 8, 0};
    for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        tick(wrong[i], 0xFF);
        PURR_CHECK(world.Seen.held == kept[i] && world.Seen.number == kept[i]);
        PURR_CHECK(world.Seen.missing == (15 & ~kept[i]));
        PURR_CHECK(world.Seen.mask == 27); // 0xFF: every bit Mask's members have (None, A, B, C, All, D), and no other
    }
    tick(Sides_Top, 4 | 32 | 64 | 128); // Bits that none of Mask's members has, alone
    PURR_CHECK(world.Seen.held == Sides_Top && world.Seen.mask == Mask_None);
    PURR_CHECK(strcmp(said(), "Top / None") == 0);
    PURR_CHECK(world.Seen.ever == 15); // Nothing a tick held was ever past the members
    finish();
}

PURR_TEST(flags_through_a_command)
{
    start();
    purr_world_tick(&world);
    choose(Sides_Left | Sides_Top, Mask_B);
    PURR_CHECK(world.Seen.commands == 1 && world.Seen.chosen == 5 && world.Seen.chosenMask == Mask_B);
    choose(Sides_Bottom, Mask_All | Mask_D);
    PURR_CHECK(world.Seen.commands == 2 && world.Seen.chosen == 8 && world.Seen.chosenMask == 27);
    choose(0, 0);
    PURR_CHECK(world.Seen.commands == 3 && world.Seen.chosen == 0 && world.Seen.chosenMask == Mask_None);
    finish();
}

// ...and so are a command's: the command still runs, with the members its values do have
PURR_TEST(flags_past_the_union_in_a_command_are_dropped)
{
    start();
    purr_world_tick(&world);
    static const int32_t wrong[] = {16, 6 | 32, 0x7FFFFFF0 | 9, -1, INT32_MIN, 0x40000000 | 1};
    static const int32_t kept[] = {0, 6, 9, 15, 0, 1};
    for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        choose(wrong[i], 0xFF);
        PURR_CHECK(world.Seen.commands == (int32_t)i + 1);
        PURR_CHECK(world.Seen.chosen == kept[i] && world.Seen.chosenMask == 27);
    }
    choose(Sides_Right, 4 | 32);
    PURR_CHECK(world.Seen.chosen == Sides_Right && world.Seen.chosenMask == Mask_None);
    finish();
}

// A flags value is the match's state: worlds that differ by one alone have different hashes and packed bytes, and
// a world copied before a tick runs it to the same world
PURR_TEST(flags_are_hashed_packed_and_rolled_back)
{
    start();
    tick(Sides_Left, Mask_A);
    static purr_world other, kept;
    purr_world_copy(&other, &world);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    other.Seen.ever = (Sides)(Sides_Left | Sides_Bottom);
    PURR_CHECK(purr_world_hash(&other) != purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    PURR_REQUIRE(size != 0 && size == purr_world_pack(&other, NULL, 0));
    uint8_t *a = malloc(size), *b = malloc(size);
    PURR_REQUIRE(a && b);
    purr_world_pack(&world, a, size);
    purr_world_pack(&other, b, size);
    PURR_CHECK(memcmp(a, b, size) != 0);
    free(a);
    free(b);
    purr_world_set_server_input(&world, (Pad){.held = (Sides)(Sides_Top | Sides_Right), .mask = Mask_C});
    purr_world_copy(&kept, &world);
    purr_world_tick(&world);
    purr_world_tick(&kept);
    PURR_CHECK(purr_world_hash(&kept) == purr_world_hash(&world));
    PURR_CHECK(kept.Seen.ever == 7 && kept.Seen.flipped == world.Seen.flipped && kept.Seen.held == 6);
    purr_world_free(&kept);
    purr_world_free(&other);
    finish();
}
