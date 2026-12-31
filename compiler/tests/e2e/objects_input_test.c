// objects_input.purr: an input's class is values on the way in, and one object for all of a tick in the match.

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity row(const int index) { return purr_entity_in_slot(&world.entities, (uint32_t)index + 1u); }

static Board board(const int index) { return purr_get_Board(&world, row(index)); }

static uint32_t alive(void)
{
    uint32_t all = 0;
    for (size_t i = 0; i < sizeof world.purr_stores / sizeof world.purr_stores[0]; i++) all += world.purr_stores[i].live_count;
    return all;
}

// What a player who holds these sends
static purr_input sent(const bool space, const bool a)
{
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, space);
    purr_button_set(&d.keyboard.a, a);
    return purr_input_sample(&d, NULL);
}

PURR_TEST(objects_input_is_filled_in_as_values)
{
    const purr_input early = sent(true, true);
    PURR_CHECK(early.Aim.at.x == 30 && early.Aim.at.y == 5); // It ended at its return, with what it had by then
    PURR_CHECK(early.Aim.keys.jump && early.Aim.reach.to.y == 0);
    const purr_input full = sent(false, false);
    PURR_CHECK(full.Aim.at.x == 31 && full.Aim.at.y == 8); // One object with both ends of the reach
    PURR_CHECK(full.Aim.reach.from.x == 31 && full.Aim.reach.from.y == 8 && full.Aim.reach.to.y == 8 && !full.Aim.keys.jump);
    PURR_CHECK(full.Look.spot.x == 0);
    PURR_CHECK(!full.Pick.maybe.ok && early.Pick.maybe.ok && early.Pick.maybe.value.x == 3 && early.Pick.maybe.value.y == 5);
}

PURR_TEST(objects_input_is_sanitized)
{
    purr_world_init(&world, 0.05f);
    purr_input in = {0};
    in.Aim.at.x = 60;
    in.Aim.at.y = 3;
    purr_world_set_input(&world, purr_player_from_index(0), in);
    PURR_CHECK(world.inputs[0].Aim.at.x == 50 && world.inputs[0].Aim.at.y == 3);
    in.Aim.at.x = -4;
    purr_world_set_input(&world, purr_player_from_index(0), in);
    PURR_CHECK(world.inputs[0].Aim.at.x == 0 && world.inputs[0].Aim.at.y == 3);
    purr_world_free(&world);
}

PURR_TEST(objects_input_is_one_for_a_tick)
{
    purr_world_init(&world, 0.05f);
    PURR_CHECK(world.All.early == 15); // Its default, as the match starts
    purr_input in = {0};
    for (int t = 0; t < 6; t++) {
        for (int p = 0; p < 2; p++) {
            in.Aim.at.x = 10 * (p + 1) + t;
            in.Aim.at.y = 5;
            in.Aim.reach.to.x = p;
            in.Aim.keys.jump = t == 2 || t == 3;
            in.Look.spot.x = p;
            purr_world_set_input(&world, purr_player_from_index(p), in);
        }
        const Board was = board(0);
        purr_world_tick(&world);
        const Board mine = board(0), theirs = board(1);
        PURR_CHECK(mine.read == 15 + t && theirs.read == 26 + t);
        // The first player's: three places have it, and what one did to it they all see
        PURR_CHECK(mine.last.id && mine.last.id == mine.kept.id && mine.last.id == world.All.other.id);
        PURR_CHECK(mine.told == (110 + t) * 1000 + 77); // ...an event's code too
        if (t) PURR_CHECK(mine.was.x == 109 + t && mine.was.y == 77);
        // The other's is its own
        PURR_CHECK(theirs.last.id == theirs.kept.id && theirs.last.id != mine.last.id);
        if (t) PURR_CHECK(theirs.was.x == 19 + t && theirs.was.y == 5);
        PURR_CHECK(mine.jumps == (t >= 2) && theirs.jumps == (t >= 2)); // The tick it's pressed
        if (t) PURR_CHECK(was.last.id != mine.last.id); // The last tick's is another
        PURR_CHECK(mine.start.x == (t > 1 ? 111 : 0) && world.All.server == 1);
        // Between two ticks there are none
        PURR_CHECK(!world.purr_inputs_made && !world.purr_input_objects0[0].at.id);
        PURR_CHECK(world.inputs[0].Aim.at.x == 10 + t && world.inputs[0].Aim.at.y == 5); // What was sent is as it was
        // ...so what's alive is what the match keeps: the last three, the first ones and the other player's last. (Built with
        // every type stored, the list of them is one too)
        static const uint32_t kept[6] = {4, 3, 5, 5, 6, 6};
        PURR_CHECK(alive() == kept[t] || alive() == kept[t] + 1u);
    }
    PURR_CHECK(world.All.turns == 6 && world.All.changes == 77 + 5);
    purr_world_free(&world);
}

// One the player may not send
PURR_TEST(objects_input_may_have_none)
{
    purr_world_init(&world, 0.05f);
    purr_input in = {0};
    for (int t = 0; t < 4; t++) {
        const bool some = t == 1 || t == 2, far = t == 2;
        memset(&in.Pick, 0, sizeof in.Pick);
        if (some) {
            in.Pick.maybe.ok = true;
            in.Pick.maybe.value.x = far ? 60 : 8;
            in.Pick.maybe.value.y = 1;
        }
        purr_world_set_input(&world, purr_player_from_index(0), in);
        purr_world_tick(&world);
        const Choice mine = purr_get_Choice(&world, row(0));
        PURR_CHECK(mine.none == (t < 2 ? 1 : t)); // None at first, one taken away as it's too far, and none again
        PURR_CHECK(mine.two.ok == (t == 1) && mine.one.ok == (t >= 1));
        PURR_CHECK(t != 1 || mine.one.value.id == mine.two.value.id);
        PURR_CHECK(mine.or == (t == 1 ? 811 : 700));
    }
    purr_world_free(&world);
}

// Two worlds with the same inputs are the same, and one put back runs again as it did
PURR_TEST(objects_input_runs_again)
{
    static purr_world saved, other;
    purr_world_init(&world, 0.05f);
    purr_input in = {0};
    uint64_t hashes[8] = {0};
    for (int run = 0; run < 2; run++) {
        for (int t = 0; t < 8; t++) {
            if (t == 3 && !run) purr_world_copy(&saved, &world);
            if (t < 3 && run) continue;
            if (t == 3 && run) purr_world_copy(&world, &saved);
            in.Aim.at.x = t * 7 % 5;
            in.Aim.keys.jump = t % 3 == 0;
            for (int p = 0; p < 2; p++) purr_world_set_input(&world, purr_player_from_index(p), in);
            purr_world_tick(&world);
            const uint64_t hash = purr_world_hash(&world);
            if (!run) hashes[t] = hash;
            PURR_CHECK(hashes[t] == hash);
            purr_world_copy(&other, &world);
            PURR_CHECK(purr_world_hash(&other) == hash);
        }
    }
    purr_world_free(&world);
    purr_world_free(&saved);
    purr_world_free(&other);
}
