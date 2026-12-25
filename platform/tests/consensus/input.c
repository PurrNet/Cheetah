#include "session_fixture.h"

// The C# script reads Space, then sorts its list in the same method. R
// reverses the sort. Run that method for an owner and an unowned copy.
static void press(void *user, uint32_t tick, void *out)
{
    (void)user;
    (void)tick;
    purr_devices d = {0};
    purr_button_set(&d.keyboard.space, true);
    purr_button_set(&d.keyboard.r, true);
    purr_button_set(&d.keyboard.tab, true);
    purr_button_set(&d.keyboard.escape, true);
    Controls input = purr_input_sample(&d, NULL);
    input.step = 23;
    *(Controls *)out = input;
}

static bool sorted(purr_world *w, purr_entity e, int jumps, int first)
{
    const Solo solo = purr_get_Solo(w, e);
    purr_text_use(&w->heap, NULL);
    const int32_t *value = purr_list_at(solo.scores, 0, sizeof(int32_t));
    return solo.jumps == jumps && value && *value == first;
}

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "consensus input: %s\n", #test); goto done; } } while (0)

static bool check_input(void)
{
    purr_world world = {0}, hosted = {0};
    purr_client *client = NULL;
    bool ok = false;
    const purr_player_id player = purr_player_from_index(0);
    purr_world_init(&world, 1.0f / 30.0f);
    const Controls neutral = world.inputs[PURR_SERVER_INPUT];
    CHECK(neutral.step == 4 && cr_neutral(&world, &neutral));
    purr_world_tick(&world);
    purr_world_player_joined(&world, player);
    purr_world_tick(&world);
    purr_entity owned = {0}, unowned = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Solo(&world, e)) continue;
        if (purr_has_Owner(&world, e)) owned = e;
        else unowned = e;
    }
    CHECK(purr_has_Solo(&world, owned) && purr_has_Solo(&world, unowned));
    // Start the unowned list out of order. Skipping the method would leave
    // the first value at 2 even though no jump was counted.
    purr_text_use(&world.heap, NULL);
    const purr_list list = purr_get_Solo(&world, unowned).scores;
    CHECK(purr_list_count(list) == 2);
    *(int32_t *)purr_list_at_mut(list, 0, sizeof(int32_t)) = 2;
    *(int32_t *)purr_list_at_mut(list, 1, sizeof(int32_t)) = 1;
    CHECK(sorted(&world, unowned, 0, 2));
    purr_world_copy(&hosted, &world);
    Controls input;
    press(NULL, 0, &input);

    purr_game game;
    cr_session_game(&game);
    CHECK(game.predict_inputs && game.let_go_inputs);
    // A real generated predictor increments every unprotected step. Keep
    // the server slot neutral even when there are no local players to skip.
    const purr_player_set none = {0};
    CHECK(game.predict_inputs(&hosted, &none) && hosted.inputs[0].step == 5 && cr_neutral(&hosted, &neutral));
    CHECK(game.let_go_inputs(&hosted, &none) && hosted.inputs[0].step == 4 && cr_neutral(&hosted, &neutral));
    CHECK(purr_world_hash(&hosted) == purr_world_hash(&world));
    purr_world_set_server_input(&hosted, input);
    CHECK(!cr_neutral(&hosted, &neutral));
    purr_world_tick(&hosted);
    CHECK(sorted(&hosted, unowned, 1, 2) && sorted(&hosted, owned, 0, 1));
    CHECK(hosted.Paused.skips == 1 && hosted.Paused.on);

    client = purr_client_create(&(purr_client_desc){.game = &game, .sample = press, .lead = 10}, 0.0);
    CHECK(client && cr_begin_play(client, 0, &world) && client->guess < client->desc.lead);
    // Check predictions on both sides of the remote-input hold limit
    // against a settled world receiving nothing except the player's input.
    for (uint32_t i = 0; i < client->desc.lead; i++) {
        purr_world_set_input(&world, player, input);
        purr_world_tick(&world);
        const purr_world *predicted = world_at(client, (uint32_t)world.Time.tick);
        CHECK(cr_neutral(predicted, &neutral) && purr_world_hash(&world) == purr_world_hash(predicted));
        CHECK(world.Progress.ticks == world.Time.tick && world.Progress.sum == 4 * world.Time.tick);
        CHECK(sorted(&world, unowned, 0, 1) && sorted(&world, owned, 1, 2));
        CHECK(!world.Paused.skips && !world.Paused.on);
    }
    // Close the first predicted tick without the player's sample. The jump
    // moves one tick later on the owned copy. No unowned input can appear
    // in the corrected tick or anywhere in the replayed tail.
    purr_world_copy(&world, purr_client_verified_world(client));
    const uint32_t first = client->verified, end = client->ahead;
    uint8_t bytes[10];
    purr_writer frame = {bytes, sizeof bytes, 0, false, false};
    purr_write_u64(&frame, 0);
    purr_write_u8(&frame, FRAME_LATE);
    purr_write_varint(&frame, 1);
    uint64_t report = 0;
    CHECK(cr_queue_pending(client, first, &frame, &report));
    client->now += 1e-6;
    play(client);
    CHECK(client->verified == first + 1u && client->ahead == end && client->again && !client->need_snapshot);
    for (uint32_t t = first; t < end; t++) {
        if (t != first) purr_world_set_input(&world, player, input);
        purr_world_tick(&world);
        const purr_world *corrected = world_at(client, t + 1u);
        CHECK(cr_neutral(corrected, &neutral) && purr_world_hash(&world) == purr_world_hash(corrected));
        if (t == first) CHECK(report == purr_world_hash(&world));
        CHECK(sorted(&world, unowned, 0, 1) && sorted(&world, owned, t != first, t == first ? 1 : 2));
    }
    ok = true;
done:
    purr_client_destroy(client);
    purr_world_free(&hosted);
    purr_world_free(&world);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "--frames") || strcmp(argv[2], "600")) return 2;
    return check_input() ? 0 : 1;
}
