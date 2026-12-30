// A player's object by the player who owns it, as the C# front end lowers it (compiler/csharp/tests/identity-player-objects,
// whose expected Purr this game is), run: a command's sender as their object, one who has none, the oldest of several, an
// object that changes hands and one that is destroyed, and every player's object in one order. Every number is worked out
// by hand from the C#.
//
// Each player who joins is given a Player with 100 coins and a Pet, and then each is made a second Player, with 1000. The
// first is theirs: of two players, 1 and 2 are the first ones and 3 and 4 the second.
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static uint32_t sequence[3];

static purr_entity shop(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Shop(&world, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity numbered(const int number)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Player(&world, e) && purr_get_Player(&world, e).number == number) return e;
    }
    return (purr_entity){0};
}

static int coins(const int number) { return purr_get_Player(&world, numbered(number)).coins; }
static Shop shown(void) { return purr_get_Shop(&world, shop()); }

// A command as Unity's side sends one: its id and the entity it is for, then what it takes
static purr_bits begin(uint8_t *bytes, const int id, const purr_entity entity)
{
    purr_bits b = {bytes, PURR_COMMAND_BYTES, 0, false};
    purr_bits_put(&b, (uint32_t)id, 16);
    purr_bits_put(&b, (uint32_t)entity.birth, 32);
    purr_bits_put(&b, (uint32_t)(entity.birth >> 32), 32);
    purr_bits_put(&b, (uint32_t)entity.lineage, 32);
    purr_bits_put(&b, (uint32_t)(entity.lineage >> 32), 32);
    return b;
}

static void send(const int player, purr_bits b)
{
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(player), 0, ++sequence[player], b.data, size));
    purr_world_tick(&world);
}

static void start(const int players)
{
    memset(sequence, 0, sizeof sequence);
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    for (int i = 0; i < players; i++) {
        purr_world_player_joined(&world, purr_player_from_index(i));
        purr_world_tick(&world);
    }
    uint8_t bytes[PURR_COMMAND_BYTES];
    for (int i = 0; i < players; i++) send(i, begin(bytes, PURR_COMMAND_ID_Game_Another, purr_entity_in_slot(&world.entities, 1)));
    purr_world_tick(&world);
}

static void buy(const int player, const int price)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = begin(bytes, PURR_COMMAND_ID_Shop_Buy, shop());
    purr_bits_put_varint(&b, purr_zigzag(price));
    send(player, b);
}

static void trade(const int player, const int to)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = begin(bytes, PURR_COMMAND_ID_Shop_Trade, shop());
    purr_bits_put_varint(&b, purr_player_from_index(to).id);
    send(player, b);
}

PURR_TEST(player_objects_a_commands_sender_is_the_object_they_own)
{
    start(2);
    buy(0, 30);
    PURR_CHECK(coins(1) == 70 && coins(3) == 1000 && coins(2) == 100);
    PURR_CHECK(purr_entity_equal(shown().last, numbered(1)));
    buy(1, 45);
    PURR_CHECK(coins(2) == 55 && coins(1) == 70);
    PURR_CHECK(purr_entity_equal(shown().last, numbered(2)));
    buy(1, 60); // More than the first of theirs has, whatever their second has
    PURR_CHECK(coins(2) == 55 && shown().sold == 2 && shown().strangers == 0);
    // On another player's own object, and on the sender's
    uint8_t bytes[PURR_COMMAND_BYTES];
    for (int player = 0; player < 2; player++) {
        purr_bits b = begin(bytes, PURR_COMMAND_ID_Player_Tip, numbered(2));
        purr_bits_put_varint(&b, purr_zigzag(5));
        send(player, b);
    }
    PURR_CHECK(coins(1) == 65 && coins(2) == 60);
    // Both ways of naming the sender, and the object of another player the command names
    purr_bits b = begin(bytes, PURR_COMMAND_ID_Shop_Give, shop());
    purr_bits_put_varint(&b, purr_player_from_index(0).id);
    purr_bits_put_varint(&b, purr_zigzag(10));
    send(1, b);
    PURR_CHECK(coins(2) == 50 && coins(1) == 75);
    b = begin(bytes, PURR_COMMAND_ID_Shop_Ring, shop());
    send(1, b);
    PURR_CHECK(shown().sold == 102);
    purr_world_free(&world);
}

PURR_TEST(player_objects_a_sender_with_none_is_null)
{
    start(1);
    buy(1, 1); // They never joined, so nothing is theirs; the Player nobody owns isn't either
    PURR_CHECK(shown().strangers == 1 && shown().sold == 0);
    PURR_CHECK(coins(9) == 5 && coins(1) == 100);
    purr_world_free(&world);
}

PURR_TEST(player_objects_follow_the_owner_and_the_oldest_left)
{
    start(2);
    trade(0, 1); // The first of player 0's becomes player 1's, and is older than both of theirs
    purr_world_tick(&world);
    buy(1, 10);
    PURR_CHECK(coins(1) == 90 && coins(2) == 100);
    buy(0, 10); // ...who has their second left
    PURR_CHECK(coins(3) == 990);
    PURR_CHECK(shown().players == 2 && shown().order == 13);
    uint8_t bytes[PURR_COMMAND_BYTES];
    send(1, begin(bytes, PURR_COMMAND_ID_Shop_Quit, shop()));
    purr_world_tick(&world);
    PURR_CHECK(purr_entity_equal(numbered(1), (purr_entity){0}));
    buy(1, 10);
    PURR_CHECK(coins(2) == 90);
    purr_world_free(&world);
}

PURR_TEST(player_objects_change_hands_at_once_for_the_code_that_gives_them)
{
    start(2);
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = begin(bytes, PURR_COMMAND_ID_Shop_Swap, shop());
    purr_bits_put_varint(&b, purr_player_from_index(1).id);
    send(0, b); // The first of player 0's: player 1's oldest now, and player 0's is their second
    PURR_CHECK(shown().handed == 131);
    purr_world_tick(&world);
    PURR_CHECK(shown().players == 2 && shown().order == 13);
    purr_world_free(&world);
}

PURR_TEST(player_objects_all_are_one_for_each_player_the_oldest_first)
{
    start(3);
    PURR_CHECK(shown().players == 3 && shown().order == 123 && shown().richest == 100);
    PURR_CHECK(purr_get_Player(&world, numbered(1)).visits > 100);
    PURR_CHECK(purr_get_Player(&world, numbered(2)).visits > 0 && purr_get_Player(&world, numbered(2)).visits < 100);
    PURR_CHECK(purr_get_Player(&world, numbered(4)).visits == 0 && purr_get_Player(&world, numbered(9)).visits == 0);
    // A player who comes back is found to have one, so the game makes no other
    const purr_entity game = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Game(&world, game));
    PURR_CHECK(purr_get_Game(&world, game).without == 3 && purr_get_Game(&world, game).made == 6);
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Game(&world, game).without == 3 && purr_get_Game(&world, game).made == 6);
    purr_world_free(&world);
}

// Match's, for a class that derives from another: by its own class, and by the one above
PURR_TEST(player_objects_of_a_class_under_another)
{
    start(2);
    uint8_t bytes[PURR_COMMAND_BYTES];
    send(1, begin(bytes, PURR_COMMAND_ID_Zoo_Pet_Feed, (purr_entity){0}));
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Zoo_Pet(&world, e)) continue;
        const bool theirs = purr_get_Owner(&world, e).player.id == purr_player_from_index(1).id;
        PURR_CHECK(purr_get_Zoo_Animal(&world, e).fed == (theirs ? 11 : 0));
        PURR_CHECK(purr_get_Zoo_Pet(&world, e).friends == 2);
        PURR_CHECK(purr_has_Zoo_Pet(&world, purr_get_Zoo_Pet(&world, e).first));
        found++;
    }
    PURR_CHECK(found == 2);
    purr_world_free(&world);
}
