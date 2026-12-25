// An async function takes the World (async_world.purr).
// Tasks that reach other entities between their waits are started by per-entity systems that run beside systems
// on other threads: the world is one thread's, tick by tick, on pools that say two, eight and sixty-four threads,
// on the platform's, beside a snapshot and after a rollback (put_off_test.h; the kept tick has tasks started
// before it that wait across it, go on after it and end after it), with every system's rows in order too,
// natively and on the web. Then, each alone: a world packed with tasks in it and unpacked by a late joiner goes on
// as the one it was packed from; a tick that starts tasks no other tick does, a prediction, leaves nothing once
// the world is put back to before it; a task whose own entity is destroyed ends with it; and a handle a task kept
// names no entity once its entity is destroyed, whatever took its slot; and what a start writes of an entity its
// starter holds a copy of is in the copy; what a Spawn said of an entity is asked again once the task has waited; and
// a wait the compiler took for sure waits at the clock's last tick too.

#include "put_off_test.h"

// The tasks waiting in a world, of every function
static uint32_t waiting(const purr_world *w)
{
    return w->purr_tasks_function_Smolder.count + w->purr_tasks_function_Scorch.count + w->purr_tasks_function_Stalk.count
         + w->purr_tasks_function_Sound.count + w->purr_tasks_function_Sweep.count + w->purr_tasks_function_Hatch.count;
}

// What the i-th task to end was started with, and 1000 for each kind after Smolder
static int32_t ended(const purr_world *w, const int32_t i)
{
    return *(const int32_t *)purr_list_read(&w->heap, w->Board.order, (uint32_t)i, sizeof(int32_t));
}

// Each target: whether it's there, what it is, and its Health; and what the tasks left on the board
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool enemy = alive && purr_has_Enemy(w, slot), has_health = alive && purr_has_Health(w, slot);
        h = PUT_OFF_MIX(h, alive);
        h = PUT_OFF_MIX(h, enemy);
        h = PUT_OFF_MIX(h, has_health);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
        }
    }
    const uint32_t tasks = waiting(w);
    h = PUT_OFF_MIX(h, w->Board.armor);
    h = PUT_OFF_MIX(h, w->Board.ended);
    h = PUT_OFF_MIX(h, w->Board.found);
    h = PUT_OFF_MIX(h, w->Board.missed);
    h = PUT_OFF_MIX(h, tasks);
    return h;
}

// What the game is a test of happened: tasks of every kind ended, others still wait, handles named no entity, and
// the targets' Health was changed by the tasks (nothing else writes `hits` of a target)
static void did(const purr_world *w)
{
    PURR_CHECK(w->Board.ended >= 40);
    PURR_CHECK(w->Board.missed >= 1);
    PURR_CHECK(w->Board.found != 0);
    PURR_CHECK(waiting(w) >= 8u);
    PURR_CHECK(w->purr_tasks_function_Smolder.count > 0 && w->purr_tasks_function_Stalk.count > 0);
    bool kinds[6] = {false, false, false, false, false, false};
    for (int32_t i = 0; i < purr_list_count(w->Board.order); i++) {
        const int32_t by = ended(w, i);
        PURR_CHECK(by >= 0 && by < 6000);
        kinds[by / 1000] = true;
    }
    PURR_CHECK(kinds[0] && kinds[1] && kinds[2] && kinds[3] && kinds[4] && kinds[5]);
    int gone = 0, changed = 0;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (purr_has_Health(w, slot) && purr_get_Health(w, slot).hits != 0) changed++;
    }
    PURR_CHECK(gone == 12 && changed >= 20);
}

static const put_off_game game = {.word = "asyncworld", .left = left, .did = did};

PURR_TEST(async_world_on_threads_is_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 3000 towers logs Mend's write each tick, beside the systems that start the tasks
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u);
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(async_world_on_the_pool_is_one_threads)
{
    put_off_pool(&game);
}
#endif

// A late joiner: the world packed at each tick, with the tasks waiting in it, and unpacked, goes on tick by tick as
// the one it was packed from, on one thread and on a pool of eight
PURR_TEST(async_world_packed_with_tasks_goes_on_the_same)
{
    static purr_world host, joined;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    uint32_t most = 0;
    for (int at = 1; at < PUT_OFF_TICKS - 1; at++) {
        purr_world_init(&host, 1.0f);
        for (int i = 0; i < at; i++) purr_world_tick(&host);
        const uint32_t tasks = waiting(&host);
        if (tasks > most) most = tasks;
        const uint32_t size = purr_world_pack(&host, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_CHECK(bytes && purr_world_pack(&host, bytes, size) == size);
        PURR_CHECK(purr_world_unpack(&joined, bytes, size));
        free(bytes);
        PURR_CHECK(waiting(&joined) == tasks);
        PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&host));
        for (int i = at; i < PUT_OFF_TICKS; i++) {
            purr_world_tick(&host);
            if (at % 2) purr_world_tick_on(&joined, &fake8);
            else purr_world_tick(&joined);
            PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&host));
            PURR_CHECK(put_off_same_packed(&joined, &host));
        }
        PURR_CHECK(left(&joined) == left(&host));
        purr_world_free(&joined);
        purr_world_free(&host);
    }
    PURR_CHECK(most >= 8u); // Tasks were in what was packed
}

// A client that predicted a tick which started tasks, and is corrected: the world put back to before the tick and
// run as the server ran it has none of them, and is the server's from then on
PURR_TEST(async_world_predicted_start_is_undone)
{
    static purr_world server, client, kept;
    purr_world_init(&server, 1.0f);
    purr_world_init(&client, 1.0f);
    for (int i = 0; i < 2; i++) {
        purr_world_tick(&server);
        purr_world_tick(&client);
    }
    purr_world_copy(&kept, &client);
    // The client predicts an order the server never had: six tasks more start, and reach their targets as they do
    client.Board.light = 1;
    purr_world_tick(&client);
    client.Board.light = 0;
    purr_world_tick(&server);
    PURR_CHECK(client.purr_tasks_function_Scorch.count == server.purr_tasks_function_Scorch.count + 6u);
    PURR_CHECK(purr_world_hash(&client) != purr_world_hash(&server));
    // ...and goes on with them for a tick, where they wait
    purr_world_tick(&client);
    PURR_CHECK(client.purr_tasks_function_Scorch.count > 0);
    // Corrected: back to the kept tick, and the two ticks again as the server had them
    purr_world_free(&client);
    purr_world_copy(&client, &kept);
    purr_world_tick(&client);
    PURR_CHECK(purr_world_hash(&client) == purr_world_hash(&server));
    PURR_CHECK(client.purr_tasks_function_Scorch.count == server.purr_tasks_function_Scorch.count);
    for (int i = 3; i < PUT_OFF_TICKS; i++) {
        purr_world_tick(&server);
        purr_world_tick(&client);
        PURR_CHECK(purr_world_hash(&client) == purr_world_hash(&server));
    }
    PURR_CHECK(put_off_same_packed(&client, &server));
    purr_world_free(&kept);
    purr_world_free(&client);
    purr_world_free(&server);
}

// A task ends with the entity it was started for, and nothing of it runs after. A fuse n starts a Scorch in each
// tick t with (t + n) % 4 == 0, which comes to its end two ticks later and says 1000 + n. The fuses with n % 4 == 1
// are destroyed at the end of tick 3, the tick their first Scorch started in: it waits when they go, and never
// says so. Those with n % 4 == 2 go at the end of tick 5, after their one Scorch ended. The others' two both end.
PURR_TEST(async_world_tasks_end_with_their_entity)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    uint32_t most = 0;
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        purr_world_tick(&w);
        if (i == 2) most = w.purr_tasks_function_Scorch.count;
        // The tick a fuse went in is the last its tasks are in the world: the pass that follows the changes ends them
        if (i == 3) PURR_CHECK(w.purr_tasks_function_Scorch.count < most + 16u);
    }
    int said[64] = {0};
    for (int32_t i = 0; i < purr_list_count(w.Board.order); i++) {
        const int32_t by = ended(&w, i);
        if (by >= 1000 && by < 1064) said[by - 1000]++;
    }
    for (int n = 0; n < 64; n++) PURR_CHECK(said[n] == (n % 4 == 1 ? 0 : n % 4 == 2 ? 1 : 2));
    purr_world_free(&w);
}

// A start's Edit of an entity whose component its starter holds a copy of is of the copy: of a system's own `mut`
// component, of a function's that the system handed it, and of the one an Edit's block around the start is of. Each
// adds 1, starts a task that doubles and adds 1 and then waits, and adds 3: 6, where a start that wrote past the
// copy would leave 4. The task adds 100 once it has waited.
PURR_TEST(async_world_start_writes_its_starters_copy)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Tap.count == 3u);
    for (int i = 0; i < 3; i++) PURR_CHECK(purr_get_Health(&w, w.Board.own.at[i]).hits == 6);
    purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Tap.count == 0u);
    for (int i = 0; i < 3; i++) PURR_CHECK(purr_get_Health(&w, w.Board.own.at[i]).hits == 106);
    purr_world_free(&w);
}

// An Edit's block is put back however it is left (spec, The World), and a task that takes the World is the first
// that can leave one by an error: `try` of a call that fails (n of 0) keeps the 1000 the block had added and ends the
// task; n of 1 runs both blocks to their ends; `fail` in the second block (n of 2) keeps its 20000 and not the 300000
// after it. Each task is gone once it has ended, whichever way.
PURR_TEST(async_world_an_edit_left_by_an_error_is_put_back)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Pry.count == 3u);
    for (int i = 0; i < 3; i++) PURR_CHECK(purr_get_Health(&w, w.Board.pried.at[i]).hits == 0);
    purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Pry.count == 0u);
    PURR_CHECK(purr_get_Health(&w, w.Board.pried.at[0]).hits == 1000);
    PURR_CHECK(purr_get_Health(&w, w.Board.pried.at[1]).hits == 321001);
    PURR_CHECK(purr_get_Health(&w, w.Board.pried.at[2]).hits == 21002);
    purr_world_free(&w);
}

// A local set to the entity a Spawn made is known to have what it was made with, so a call through an Entity<T> of
// it makes no test, in the tick it was made in. A task goes on in later ticks: every other entity Hatch made has
// lost its Enemy by then, and the Edit through the Entity<Enemy> changes nothing of those
PURR_TEST(async_world_what_a_spawn_said_is_asked_again_after_a_wait)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) purr_world_tick(&w);
    PURR_CHECK(w.purr_tasks_function_Hatch.count == 0u);
    for (int n = 0; n < 6; n++) {
        const purr_entity made = w.Board.hatched.at[n];
        PURR_CHECK(purr_entity_alive(&w.entities, made) && purr_has_Health(&w, made));
        PURR_CHECK(purr_has_Enemy(&w, made) == (n % 2 == 0));
        PURR_CHECK(purr_get_Health(&w, made).hits == (n % 2 == 0 ? 5000 : 0));
    }
    purr_world_free(&w);
}

// The clock's last tick: a tick after it is no later tick, so a wait of a tick can't be told from none there by the
// count alone, and what follows a wait the compiler took for sure is no reach of the starter's. Such a wait waits
// there too, and the task goes on in that tick's own pass. A Smolder started in the last tick has not ended two
// ticks on (it has three waits to make), where one that ran on inside its starter would have ended at once.
PURR_TEST(async_world_sure_wait_waits_at_the_clocks_last_tick)
{
    static purr_world w, on;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    purr_world_init(&w, 1.0f);
    purr_world_init(&on, 1.0f);
    w.Time.tick = on.Time.tick = INT32_MAX - 1;
    for (int i = 0; i < 2; i++) {
        purr_world_tick(&w);
        purr_world_tick_on(&on, &fake8);
        PURR_CHECK(purr_world_hash(&on) == purr_world_hash(&w));
    }
    PURR_CHECK(w.purr_tasks_function_Smolder.count >= 10u);
    for (int32_t i = 0; i < purr_list_count(w.Board.order); i++) PURR_CHECK(ended(&w, i) >= 1000);
    purr_world_free(&on);
    purr_world_free(&w);
}

// A handle a task kept across its waits: once its entity is destroyed it names none, whatever was made in its slot
// since. Stalk counts each one it found gone, and changes nothing through it
PURR_TEST(async_world_kept_handles_name_no_entity_once_theirs_is_gone)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    // Where each target is kept, before any goes
    uint32_t place[48];
    for (int i = 0; i < 48; i++) {
        place[i] = UINT32_MAX;
        for (uint32_t k = 0; k < w.entities.next_unused; k++) {
            if (purr_entity_equal(purr_entity_in_slot(&w.entities, k), w.Board.slots.at[i])) place[i] = k;
        }
        PURR_CHECK(place[i] != UINT32_MAX);
    }
    for (int i = 0; i < PUT_OFF_TICKS; i++) purr_world_tick(&w);
    // The places of the ones that went were taken by entities made after, each a Late one with a Health of its own:
    // no task that held the old handle changed it
    int gone = 0, taken = 0;
    for (int i = 0; i < 48; i++) {
        if (purr_entity_alive(&w.entities, w.Board.slots.at[i])) continue;
        gone++;
        const purr_entity now = purr_entity_in_slot(&w.entities, place[i]);
        if (!purr_entity_alive(&w.entities, now)) continue;
        taken++;
        PURR_CHECK(!purr_entity_equal(now, w.Board.slots.at[i]));
        PURR_CHECK(purr_has_Late(&w, now) && purr_get_Health(&w, now).hits == 0);
    }
    PURR_CHECK(gone == 12 && taken >= 1);
    // Stalk found its prey gone, and said so, as many times as one thread's world says
    PURR_CHECK(w.Board.missed >= 1);
    purr_world_free(&w);
}
