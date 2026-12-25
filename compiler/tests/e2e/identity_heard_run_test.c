// Identities that hear the match's own events, for a game written in C# (compiler/csharp/tests/identity-heard, whose
// lowered Purr this is). A player joining or leaving is sent to the match, and every entity that has the class hears
// it, in the entities' order: the order a loop over the class goes in, which is the simulation's own (the same on
// every machine, and not the order they were made in), so nothing below takes it for granted.
//
// The scene: four lobbies (the first at (10, 0, 0) with one place open; the second with three; the third closed; the
// fourth with no roster, at (1, 0, 0) under the first), three seats, two boards and two greeters. Three players join, then the
// second and the third leave. Every number below is worked out by hand from the C#.
//
// What a Board's [On<T>, Local] handlers write is no part of this test: a class's own [On<T>, Local] is plain C# Unity's
// runner calls on its object, which no Purr runs. One that changes its own [Local] field as this
// machine hears PlayerJoined, on every object of its class, is the Heralds' in
// unity/Identities/Assets/Tests/Play/ViewsTests.cs (AnOnLocalHearsAnEventOfPurrsOwn).

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_event_log events;

static void tick(void)
{
    purr_world_tick_events(&world, NULL, &events);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    events = (purr_event_log){0};
    // The scene is made in the first tick, and the fourth lobby is under the first from the end of the second
    for (int i = 0; i < 3; i++) tick();
}

static void stop(void)
{
    purr_event_log_free(&events);
    purr_world_free(&world);
}

static void join(const int32_t player)
{
    purr_world_player_joined(&world, purr_player_from_index(player));
    tick();
}

static void leave(const int32_t player)
{
    purr_world_player_left(&world, purr_player_from_index(player));
    tick();
}

static purr_entity lobby(const int32_t number)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Lobby(&world, e) && purr_get_Lobby(&world, e).number == number) return e;
    }
    return (purr_entity){0};
}

static Lobby the_lobby(const int32_t number)
{
    return purr_get_Lobby(&world, lobby(number));
}

static purr_entity board(int32_t nth)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Board(&world, e) && nth-- == 0) return e;
    }
    return (purr_entity){0};
}

static int32_t seats_taken(void)
{
    int32_t taken = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Seat(&world, e) && purr_get_Seat(&world, e).taken) taken++;
    }
    return taken;
}

static bool none(const purr_entity e)
{
    return purr_entity_equal(e, (purr_entity){0});
}

static bool player_is(const purr_player_id player, const int32_t index)
{
    return purr_player_equal(player, purr_player_from_index(index));
}

static bool at(const purr_float3 v, const float x, const float y, const float z)
{
    return v.x == x && v.y == y && v.z == z;
}

// Every lobby hears each join, once, in the entities' order. `heardAt` is the count of hearings before its own, so a
// join's four are four numbers in a row, and the lobbies in that order are the rows of a loop written by hand
// (Game.Order, which keeps their numbers a digit each)
PURR_TEST(identity_heard_run_every_entity_hears_a_join_in_the_entities_order)
{
    start();
    for (int32_t number = 1; number <= 4; number++) {
        PURR_REQUIRE(!none(lobby(number)));
        PURR_CHECK(the_lobby(number).players == 0 && the_lobby(number).heardAt == -1);
    }
    join(0);
    PURR_CHECK(world.Score.heard == 4);
    int32_t heard[4] = {0};
    uint32_t seen = 0;
    for (int32_t number = 1; number <= 4; number++) {
        const Lobby l = the_lobby(number);
        PURR_CHECK(l.players == 1 && player_is(l.last, 0));
        PURR_REQUIRE(l.heardAt >= 0 && l.heardAt < 4);
        heard[l.heardAt] = number;
        seen |= 1u << l.heardAt;
    }
    PURR_CHECK(seen == 0xF);
    PURR_CHECK(world.Score.order == heard[0] * 1000 + heard[1] * 100 + heard[2] * 10 + heard[3]);
    join(1);
    join(2);
    // The same order each time
    PURR_CHECK(world.Score.heard == 12);
    for (int32_t at = 0; at < 4; at++) {
        const Lobby l = the_lobby(heard[at]);
        PURR_CHECK(l.players == 3 && player_is(l.last, 2) && l.heardAt == 8 + at);
    }
    // A board hears it too, whatever it had
    PURR_CHECK(purr_get_Board(&world, board(0)).players == 3 && purr_get_Board(&world, board(1)).players == 8);
    stop();
}

// A method that a class overrides is heard once by each, the override by an object of its class alone
PURR_TEST(identity_heard_run_an_override_is_heard_in_its_base_place)
{
    start();
    join(0);
    join(1);
    int32_t greeters = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Greeter(&world, e)) continue;
        greeters++;
        PURR_CHECK(purr_get_Greeter(&world, e).greeted == (purr_has_LoudGreeter(&world, e) ? 20 : 2));
    }
    PURR_CHECK(greeters == 2);
    stop();
}

// A filter written ([Without<Closed>]) and a test at the top that is one (TryGetComponent) say which lobbies
// hear it; the method changes another component of its entity and the seats it finds, and what an earlier lobby
// changed is there for the next
PURR_TEST(identity_heard_run_only_the_entities_its_filters_leave)
{
    start();
    join(0);
    // The first lobby and the second each take a seat, and not the same one: the later reads what the earlier left
    const purr_entity first = the_lobby(1).seat, second = the_lobby(2).seat;
    PURR_REQUIRE(!none(first) && !none(second));
    PURR_CHECK(!purr_entity_equal(first, second));
    PURR_CHECK(world.Score.seated == 2 && seats_taken() == 2);
    PURR_CHECK(purr_get_Roster(&world, lobby(1)).open == 0 && purr_get_Roster(&world, lobby(2)).open == 2);
    PURR_CHECK(purr_get_Seat(&world, first).taken && player_is(purr_get_Seat(&world, first).player, 0));
    PURR_CHECK(purr_get_Seat(&world, second).taken && player_is(purr_get_Seat(&world, second).player, 0));
    // `this` as a value is the lobby that seated: the event each seat was sent names it
    PURR_CHECK(purr_entity_equal(purr_get_Seat(&world, first).by, lobby(1)));
    PURR_CHECK(purr_entity_equal(purr_get_Seat(&world, second).by, lobby(2)));
    // A method that only reads its own runs after it, as the file has them: two seats taken
    PURR_CHECK(world.Score.taken == 2);
    join(1);
    // The first has no place open and says so; the second takes the last seat
    const purr_entity third = the_lobby(2).seat;
    PURR_CHECK(the_lobby(1).full && !the_lobby(2).full && purr_entity_equal(the_lobby(1).seat, first));
    PURR_REQUIRE(!none(third));
    PURR_CHECK(!purr_entity_equal(third, first) && !purr_entity_equal(third, second));
    PURR_CHECK(player_is(purr_get_Seat(&world, third).player, 1) && purr_entity_equal(purr_get_Seat(&world, third).by, lobby(2)));
    PURR_CHECK(world.Score.seated == 3 && world.Score.taken == 5 && seats_taken() == 3);
    join(2);
    // No seat left: the second has a place open and nothing to give
    PURR_CHECK(the_lobby(2).full && purr_get_Roster(&world, lobby(2)).open == 1 && purr_entity_equal(the_lobby(2).seat, third));
    PURR_CHECK(world.Score.seated == 3 && world.Score.taken == 8);
    // The closed lobby and the one with no roster never heard `Seat`
    PURR_CHECK(!the_lobby(3).full && purr_get_Roster(&world, lobby(3)).open == 3 && none(the_lobby(3).seat));
    PURR_CHECK(!the_lobby(4).full && !purr_has_Roster(&world, lobby(4)) && none(the_lobby(4).seat));
    stop();
}

// A leave: each lobby moves and reads where it is in the world, which for the fourth is under the first; a method of
// its own is called for the entity; a method that names only its entity sends it an event
PURR_TEST(identity_heard_run_a_leave_moves_each_and_reads_its_place)
{
    start();
    join(0);
    join(1);
    join(2);
    const purr_entity freed = the_lobby(2).seat;
    // Whether the first hears before the fourth, which is under it: its move is then in what the fourth reads
    const float above = the_lobby(1).heardAt < the_lobby(4).heardAt ? 2.0f : 0.0f;
    leave(1);
    PURR_CHECK(at(purr_get_Transform(&world, lobby(1)).localPosition, 10, 2, 0) && at(the_lobby(1).place, 10, 2, 0));
    PURR_CHECK(at(the_lobby(2).place, 0, 2, 0) && at(the_lobby(3).place, 0, 2, 0));
    // The first's place, (10, 0, 0) and its move if it heard first, and its own (1, 2, 0)
    PURR_CHECK(at(purr_get_Transform(&world, lobby(4)).localPosition, 1, 2, 0) && at(the_lobby(4).place, 11, 2 + above, 0));
    // The one who left was not the last to join: nothing cleared
    PURR_CHECK(the_lobby(1).players == 3 && !none(the_lobby(1).seat));
    // Each lobby adds every lobby's number: four times 1 + 2 + 3 + 4
    PURR_CHECK(world.Score.counted == 40);
    // Each seat sent itself Freed: the one the second player had is free, and keeps who seated it
    PURR_CHECK(seats_taken() == 2 && !purr_get_Seat(&world, freed).taken);
    PURR_CHECK(purr_entity_equal(purr_get_Seat(&world, freed).by, lobby(2)));
    leave(2);
    PURR_CHECK(at(the_lobby(1).place, 10, 4, 0) && at(the_lobby(4).place, 11, 6 + above, 0));
    // The last to join left: Clear() ran for each
    for (int32_t number = 1; number <= 4; number++) {
        const Lobby l = the_lobby(number);
        PURR_CHECK(l.players == 0 && none(l.seat) && player_is(l.last, 2));
    }
    PURR_CHECK(world.Score.counted == 80 && seats_taken() == 2);
    stop();
}
