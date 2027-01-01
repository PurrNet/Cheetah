#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_helpers)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    static const purr_devices devices;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    uint32_t live = 0;
    for (int tick = 0; tick < 8; tick++) {
        purr_event_log events = {0};
        purr_world_tick_events(&world, NULL, &events);
        purr_local_events(&local, &events);
        purr_event_log_free(&events);
        const uint64_t hash = purr_world_hash(&world);
        for (int i = 0; i < 3; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(purr_world_hash(&world) == hash);
        PURR_CHECK(purr_input_sample(&devices, &local).count == 21);
        PURR_CHECK(purr_input_sample(&devices, NULL).count == 21);
        Controls sent = {.count = 60};
        purr_world_set_input(&world, purr_player_from_index(0), sent);
        PURR_CHECK(world.inputs[0].count == 50);
        const int best = 11 + 10 * tick, second = 104 + 100 * tick; // The first two rows' counts, whichever name they have
        const Seen *seen = &local.Seen;
        PURR_CHECK(seen->made == 73);
        PURR_CHECK(seen->total == (best + 2 + 10 * (tick + 1) + 3 + tick) * 10000 + 1811);
        PURR_CHECK(seen->low == (best <= 30 ? 200 + best : 104));
        PURR_CHECK(seen->first == 1);
        PURR_CHECK(seen->more == (second + 5) * 100 + 3);
        PURR_CHECK(seen->two == best * 100 + 7);
        PURR_CHECK(seen->tried == best * 100 + 8);
        PURR_CHECK(seen->found == second + 100);
        PURR_CHECK(seen->marked == 2105);
        PURR_CHECK(seen->told == second + 19);
        PURR_CHECK(seen->waited == 17026);
        // What frames make goes as they end, but for what the local state keeps
        uint32_t now = 0;
        for (size_t i = 0; i < sizeof local.purr_stores / sizeof *local.purr_stores; i++) now += local.purr_stores[i].live_count;
        if (tick == 1) live = now;
        PURR_CHECK(tick < 1 || (now == live && now <= 2));
    }
    purr_local_free(&local);
    purr_world_free(&world);
}
