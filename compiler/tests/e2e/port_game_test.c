// The porter's game, run (compiler/csharp/tests/port/game, whose ported Purr this is): three MonoBehaviours a
// developer wrote, made simulated by the porter with nothing changed by hand. The walker's Update, an OnTick now, runs
// once a tick, the coin's takes the coin and changes the score, another script, through its reference, and the shop's
// button method, which the porter made a command, runs at a tick when a player sends it, as many times as it may.
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Spawned by the scene's Setup in this order (Support.cs): the walker, the score, the coin a unit to the right
static purr_entity WALKER, SCORE, COIN;
static uint32_t sequence; // Of player 0's commands

static void start(void)
{
    sequence = 0;
    purr_world_init(&world, 1.0f / 30.0f);
    WALKER = purr_entity_in_slot(&world.entities, 1);
    SCORE = purr_entity_in_slot(&world.entities, 2);
    COIN = purr_entity_in_slot(&world.entities, 3);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// The button's call, as Unity's side sends a command of the score's: its id and the entity it is for, from player 0
static void buy(void)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, PURR_COMMAND_ID_Score_Buy, 16);
    purr_bits_put(&b, (uint32_t)SCORE.birth, 32);
    purr_bits_put(&b, (uint32_t)(SCORE.birth >> 32), 32);
    purr_bits_put(&b, (uint32_t)SCORE.lineage, 32);
    purr_bits_put(&b, (uint32_t)(SCORE.lineage >> 32), 32);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, ++sequence, bytes, size));
}

// The walker's Update, written by the porter as a [Simulate] method: once a tick, Time.deltaTime the tick's length
PURR_TEST(port_game_the_walker_moves_once_a_tick)
{
    start();
    PURR_REQUIRE(purr_has_Mover(&world, WALKER) && purr_has_Score(&world, SCORE) && purr_has_Pickup(&world, COIN));
    ticks(30);
    PURR_CHECK(purr_get_Mover(&world, WALKER).steps == 30);
    Transform at = purr_get_Transform(&world, WALKER);
    // Speed 3 for 30 ticks of 1/30 second
    PURR_CHECK(at.localPosition.x > 2.999f && at.localPosition.x < 3.001f);
    purr_world_free(&world);
}

// The coin's Update reaches the walker and the score through its references: as the walker passes it, the coin
// adds its worth to the score, another script's state, and is destroyed
PURR_TEST(port_game_the_coin_is_taken_and_the_score_changed)
{
    start();
    ticks(8); // 0.8 of the unit walked
    PURR_CHECK(purr_has_Pickup(&world, COIN));
    PURR_CHECK(purr_get_Score(&world, SCORE).points == 0);
    ticks(4); // 1.2: passed
    PURR_CHECK(!purr_has_Pickup(&world, COIN));
    PURR_CHECK(purr_get_Score(&world, SCORE).points == 5);
    ticks(30);
    PURR_CHECK(purr_get_Score(&world, SCORE).points == 5); // Taken once
    purr_world_free(&world);
}

// The button's method, made a command: nothing runs it but a player's call, which runs it at the next tick, and
// then only while it may (points 3 or more)
PURR_TEST(port_game_the_button_runs_as_a_command)
{
    start();
    ticks(12);
    PURR_REQUIRE(purr_get_Score(&world, SCORE).points == 5);
    PURR_CHECK(purr_get_Score(&world, SCORE).bought == 0);
    buy();
    ticks(1);
    Score score = purr_get_Score(&world, SCORE);
    PURR_CHECK(score.points == 2 && score.bought == 1);
    buy(); // Two points: the method does nothing
    ticks(1);
    score = purr_get_Score(&world, SCORE);
    PURR_CHECK(score.points == 2 && score.bought == 1);
    ticks(10);
    PURR_CHECK(purr_get_Score(&world, SCORE).bought == 1); // Nothing ran it on its own
    purr_world_free(&world);
}

// The same inputs give the same world, tick by tick
PURR_TEST(port_game_runs_the_same_twice)
{
    start();
    ticks(12);
    buy();
    ticks(5);
    const uint64_t first = purr_world_hash(&world);
    purr_world_free(&world);
    start();
    ticks(12);
    buy();
    ticks(5);
    PURR_CHECK(purr_world_hash(&world) == first);
    purr_world_free(&world);
}
