// Calls for another entity wherever C# allows one, as the C# front end lowers them (compiler/csharp/tests/identity-given,
// whose expected Purr this game is), run: under `?.` and `??`, on a query's row, one an Armored overrides, one with a type
// parameter, one that starts a coroutine in the middle of a line, a coroutine that waits for another object's, one through
// an interface that changes the object it is handed, code an event and a field hold that starts coroutines and loops over
// what it finds, `base.Counts()` whose body loops, overloads that each loop, and a command, with what it starts and has
// called later, sent to one of a class and one of a class under it. Every number is worked out by hand from the C#.
//
// A tick is a tenth of a second. The rows' method runs before the Watcher's in a tick (the schedule has the order), and
// tasks go on after a tick's systems, as Unity's coroutines go on after its Updates.
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity SECOND, FIRST, WATCHER, TALLY, TWICE, CASTER, WIZARD, SUMMER;
static uint32_t sequence;

static void start(void)
{
    sequence = 0;
    purr_world_init(&world, 0.1f);
    SECOND = purr_entity_in_slot(&world.entities, 1);
    FIRST = purr_entity_in_slot(&world.entities, 2);
    WATCHER = purr_entity_in_slot(&world.entities, 4);
    TALLY = purr_entity_in_slot(&world.entities, 5);
    TWICE = purr_entity_in_slot(&world.entities, 6);
    CASTER = purr_entity_in_slot(&world.entities, 7);
    WIZARD = purr_entity_in_slot(&world.entities, 8);
    SUMMER = purr_entity_in_slot(&world.entities, 11); // After two Units, worth 3 and 4
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// `Cast(times)`, as Unity's side sends a command of an entity's: its id and the entity, then what it takes
static void cast(purr_entity entity, int32_t times)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, PURR_COMMAND_ID_Caster_Cast, 16);
    purr_bits_put(&b, (uint32_t)entity.birth, 32);
    purr_bits_put(&b, (uint32_t)(entity.birth >> 32), 32);
    purr_bits_put(&b, (uint32_t)entity.lineage, 32);
    purr_bits_put(&b, (uint32_t)(entity.lineage >> 32), 32);
    purr_bits_put_varint(&b, purr_zigzag(times));
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, ++sequence, bytes, size));
}

// `row.body.Take(2); row.body.Shove(1);`: a Body loses 2 a tick and an Armored, whose `Take` is its own, 1. Each is moved
PURR_TEST(identity_given_a_rows_call_runs_its_entitys_own)
{
    start();
    ticks(1);
    PURR_REQUIRE(purr_has_Body(&world, FIRST) && purr_has_Armored(&world, SECOND) && purr_has_Watcher(&world, WATCHER));
    const int first = purr_get_Body(&world, FIRST).hp, second = purr_get_Body(&world, SECOND).hp;
    ticks(3);
    PURR_CHECK(purr_get_Body(&world, FIRST).hp == first - 6);
    PURR_CHECK(purr_get_Body(&world, SECOND).hp == second - 3);
    PURR_CHECK(purr_get_Body(&world, FIRST).shoved == 4 && purr_get_Body(&world, SECOND).shoved == 4);
    PURR_CHECK(purr_get_Transform(&world, SECOND).localPosition.x == 4.0f);
}

// The Watcher's first tick: `Next()` counts each time it is asked, so what is tested and read is one call's
PURR_TEST(identity_given_what_a_call_gives_is_worked_out_once)
{
    start();
    ticks(1);
    const Watcher w = purr_get_Watcher(&world, WATCHER);
    const Body first = purr_get_Body(&world, FIRST), second = purr_get_Body(&world, SECOND);
    PURR_CHECK(w.read == 19);              // The second's hp, after the rows' 1
    PURR_CHECK(w.picked == 1);             // The second has no next: the first
    PURR_CHECK(second.asked == 20);        // Asked twice, and nothing was hit through it
    PURR_CHECK(w.kept == 1);
    PURR_CHECK(first.asked == 121);        // Asked twice, kept once, and handed to `Hurt`
    PURR_CHECK(first.hp == 18);            // The rows' 2
    PURR_CHECK(second.hp == 14);           // The rows' 1, half of 8, and `Hurt`'s 1
    PURR_CHECK(w.bled == 18 * 100 + 15);   // ...which came after
}

// `Bleed` starts its entity's own `Burn` (a Body's ends after 0.2 seconds, an Armored's after 0.1). In the fourth tick the
// Watcher waits for the first's, run in its own coroutine, then for the second's, which is the second's
PURR_TEST(identity_given_a_coroutine_waits_for_anothers)
{
    start();
    ticks(1);
    PURR_CHECK(purr_get_Body(&world, FIRST).burns == 1 && purr_get_Body(&world, SECOND).burns == 100);
    ticks(1);
    PURR_CHECK(purr_get_Body(&world, FIRST).burns == 1 && purr_get_Body(&world, SECOND).burns == 1100);
    ticks(1);
    PURR_CHECK(purr_get_Body(&world, FIRST).burns == 11);
    ticks(1);
    PURR_CHECK(purr_get_Body(&world, FIRST).burns == 12 && purr_get_Watcher(&world, WATCHER).waited == 0);
    ticks(2);
    PURR_CHECK(purr_get_Body(&world, FIRST).burns == 22 && purr_get_Watcher(&world, WATCHER).waited == 6);
    PURR_CHECK(purr_get_Body(&world, SECOND).burns == 1200 && purr_get_Watcher(&world, WATCHER).waitedBoth == 0);
    ticks(1);
    PURR_CHECK(purr_get_Body(&world, SECOND).burns == 2200 && purr_get_Watcher(&world, WATCHER).waitedBoth == 7);
}

// `Rang?.Invoke(); then?.Invoke();` in the tenth tick: the listener loops over what it finds, and `Fade` starts a coroutine,
// twice, each over after the next tick's systems
PURR_TEST(identity_given_code_that_is_raised_loops_and_starts_coroutines)
{
    start();
    ticks(9);
    PURR_CHECK(purr_get_Watcher(&world, WATCHER).counted == 0);
    ticks(1);
    PURR_CHECK(purr_get_Watcher(&world, WATCHER).counted == purr_get_Body(&world, FIRST).hp + purr_get_Body(&world, SECOND).hp);
    PURR_CHECK(purr_get_Watcher(&world, WATCHER).faded == 0);
    ticks(1);
    PURR_CHECK(purr_get_Watcher(&world, WATCHER).faded == 2);
}

// `base.Counts()`, whose body loops over the bodies: once for a Tally, twice and a thousand for a Twice
PURR_TEST(identity_given_a_base_methods_loop)
{
    start();
    ticks(5);
    const int once = purr_get_Tally(&world, TALLY).total;
    PURR_CHECK(once == 2 * (1 + 2 + 3 + 4 + 5));
    PURR_CHECK(purr_get_Tally(&world, TWICE).total == 2 * once + 5000);
}

// `Sum(2) + Sum(2f) + Sum(true)`: overloads take what each needs in one order, and each call for a row is for its own loop's
PURR_TEST(identity_given_overloads_that_loop_call_their_own_rows)
{
    start();
    ticks(1);
    PURR_REQUIRE(purr_has_Summer(&world, SUMMER));
    PURR_CHECK(purr_get_Summer(&world, SUMMER).all == (3 + 4) * 2 + (1 + (3 + 4) * 2) + (3 + 4));
    ticks(2);
    PURR_CHECK(purr_get_Summer(&world, SUMMER).places == 3 * 2); // The one Siren's 2, each tick
}

// `Cast(2)`: a Caster spends its `Cost` twice (3 while it has more than 15 mana, then 2) and once more after `Chime`, a
// Wizard its own, 4 until its `Chime` adds one. What each starts and has called later is its class's too
PURR_TEST(identity_given_a_command_runs_what_its_entitys_class_has)
{
    start();
    ticks(1);
    PURR_REQUIRE(purr_has_Caster(&world, CASTER) && !purr_has_Wizard(&world, CASTER) && purr_has_Wizard(&world, WIZARD));
    cast(CASTER, 2);
    cast(WIZARD, 2);
    ticks(1);
    PURR_CHECK(purr_get_Caster(&world, CASTER).mana == 20 - 3 - 3 - 2);
    PURR_CHECK(purr_get_Caster(&world, CASTER).chimed == 14);
    PURR_CHECK(purr_get_Caster(&world, WIZARD).mana == 20 - 4 - 4 - 5);
    PURR_CHECK(purr_get_Caster(&world, WIZARD).chimed == 1200 && purr_get_Wizard(&world, WIZARD).wit == 5);
    PURR_CHECK(purr_get_Caster(&world, CASTER).fizzled == 0 && purr_get_Caster(&world, WIZARD).fizzled == 0);
    ticks(4);
    PURR_CHECK(purr_get_Caster(&world, CASTER).chanted == 11 && purr_get_Caster(&world, WIZARD).chanted == 1100);
    PURR_CHECK(purr_get_Caster(&world, CASTER).fizzled == 1 && purr_get_Caster(&world, WIZARD).fizzled == 5);
}
