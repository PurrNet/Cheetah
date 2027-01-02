#include "session_fixture.h"
#include "finish_local.h"

// The local player predicts a win on the second tick after joining.
static void sprint(void *user, uint32_t tick, void *out)
{
    *(Stride *)out = (Stride){.step = tick == *(const uint32_t *)user ? 5 : 0};
}

static bool outcome(const purr_world *w, uint32_t winner, int32_t score)
{
    return purr_game_api.ended(w) == (winner != 0) && w->Race.winner.id == winner &&
           w->Race.score == score && w->Race.ticks == w->Time.tick;
}

// A returning client starts from a packed world. The final state itself
// must carry the finish even though it has no local event log.
static bool restore_finish(const purr_world *w)
{
    purr_world restored = {0};
    uint32_t size;
    uint8_t *bytes = purr_game_api.pack_delta(w, NULL, NULL, 0, false, &size);
    const bool ok = bytes && purr_game_api.unpack_delta(&restored, NULL, bytes, size) &&
                    outcome(&restored, w->Race.winner.id, w->Race.score) &&
                    purr_world_hash(&restored) == purr_world_hash(w);
    free(bytes);
    purr_world_free(&restored);
    return ok;
}

// The relay supplies only the accepted inputs. Independently run that same
// prefix from the start and compare it with every hash the client reports.
static bool cr_close_tick(purr_client *c, purr_world *replay, uint32_t slot, int32_t step, bool late)
{
    const uint32_t tick = c->verified;
    if ((uint32_t)replay->Time.tick != tick || purr_game_api.ended(replay)) return false;
    uint8_t bytes[CR_BYTES + 16];
    purr_writer frame = {bytes, sizeof bytes, 0, false, false};
    purr_write_u64(&frame, 0);
    purr_write_u8(&frame, step ? FRAME_INPUTS : late ? FRAME_LATE : 0);
    if (step || late) purr_write_varint(&frame, 1u << slot);
    if (step) {
        const Stride input = {.step = step};
        uint8_t data[CR_BYTES];
        const uint32_t size = purr_game_api.write_input(&input, data, sizeof data);
        if (!size) return false;
        purr_write_varint(&frame, size);
        purr_write_bytes(&frame, data, size);
        purr_world_set_input(replay, purr_player_from_index((int32_t)slot), input);
    }
    purr_world_tick(replay);
    uint64_t report = 0;
    if (!cr_queue_pending(c, tick, &frame, &report)) return false;
    c->now += 1e-6;
    play(c);
    return !c->need_snapshot && c->verified == tick + 1u && report == purr_world_hash(replay) &&
           report == purr_world_hash(purr_client_verified_world(c));
}

typedef enum finish_case { KEEP_WIN, CORRECT_WIN, REPLAY_WIN, REWIND_WIN } finish_case;

// On two presentation frames the settled winning tick is heard exactly once.
bool cr_show_win(const purr_world *world, purr_event_log *events, uint32_t slot)
{
    if (events->count != 1) return false;
    purr_local local = {0};
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index((int32_t)slot), 0, false, false, "");
    const purr_devices devices = {0};
    purr_views views = {0};
    bool ok = true;
    for (int i = 0; i < 2; i++) {
        purr_views_begin(&views, &devices);
        purr_local_events(&local, events);
        purr_frame(world, NULL, 1, world, NULL, 1, &local, &views);
        if (local.Board.finishes != 1 || local.Board.winner.id != world->Race.winner.id) ok = false;
    }
    purr_local_free(&local);
    return ok;
}

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "consensus finish %d: %s\n", which, #test); goto done; } } while (0)

static bool check_finish(finish_case which)
{
    purr_world replay = {0};
    purr_client *c = NULL;
    purr_event_log events = {.taken = true};
    purr_game game;
    cr_session_game(&game);
    bool ok = false;
    purr_world_init(&replay, 1.0f / CR_RATE);
    purr_world_player_joined(&replay, purr_player_from_index(0));
    purr_world_player_joined(&replay, purr_player_from_index(1));
    purr_world_tick(&replay);
    CHECK(game.ended && outcome(&replay, 0, 0));
    uint32_t attempt = (uint32_t)replay.Time.tick + 1u;
    c = purr_client_create(&(purr_client_desc){
        .game = &game, .sample = sprint, .user = &attempt, .lead = 2, .events = &events}, 0.0);
    CHECK(c && cr_begin_play(c, 0, &replay));
    CHECK(outcome(purr_client_world(c), 1, 5) && outcome(purr_client_verified_world(c), 0, 0));
    // Let the clock run several ticks past the prediction while waiting for
    // confirmation. It must remain possible to correct a predicted finish.
    c->now += 6.25 / CR_RATE;
    play(c);
    CHECK(c->ahead == attempt + 1u && !events.count);
    CHECK(cr_close_tick(c, &replay, 0, 0, false) && c->verified == attempt && !events.count);
    if (which == KEEP_WIN) {
        const uint32_t ran = c->ran;
        CHECK(cr_close_tick(c, &replay, 0, 5, false) && c->ran == ran);
    } else {
        // The winning local input missed its deadline. Both the winner
        // and the finish flag disappear, and prediction can advance again.
        CHECK(cr_close_tick(c, &replay, 0, 0, true) && c->ahead > attempt + 2u);
        CHECK(outcome(purr_client_verified_world(c), 0, 0) && outcome(purr_client_world(c), 0, 0));
        CHECK(!events.count);
        if (which == CORRECT_WIN) {
            // A settled opponent win cuts off the outstanding prediction tail.
            CHECK(cr_close_tick(c, &replay, 1, 7, false));
        } else {
            // Holding the other player's stride now predicts a finish in
            // five ticks. A faster second stride moves it two ticks earlier.
            const uint32_t start = c->verified;
            CHECK(cr_close_tick(c, &replay, 1, 1, false) && c->ahead == start + 5u);
            CHECK(outcome(purr_client_world(c), 2, 5) && !events.count);
            const purr_view_worlds view = purr_client_view(c);
            CHECK(view.current == purr_client_world(c));
            CHECK(!view.previous || (uint32_t)((const purr_world *)view.previous)->Time.tick + 1u == c->ahead);
            if (which == REWIND_WIN) {
                // A long server stall brings the clock back into a span
                // that the in-place rerun never saved. Rebuild that world.
                CHECK(!world_kept(c, start + 3u));
                c->heard_timed = true;
                c->heard_update = c->updates;
                c->far = 1;
                c->heard_tick = c->verified;
                c->now += (c->w.prediction + 5.0) / c->tick_rate;
                play(c);
                CHECK(c->ahead == start + 3u && world_kept(c, c->ahead));
                const purr_world *current = purr_client_world(c);
                CHECK((uint32_t)current->Time.tick == c->ahead && outcome(current, 0, 0));
                CHECK(purr_client_view(c).current == current && !events.count);
            }
            CHECK(cr_close_tick(c, &replay, 1, 2, false) && c->ahead == start + 3u);
            CHECK(outcome(purr_client_world(c), 2, 5) && outcome(purr_client_verified_world(c), 0, 0));
            CHECK(!events.count && c->again);
            CHECK(cr_close_tick(c, &replay, 1, 0, false)); // Unchanged stride.
        }
    }
    const uint32_t winner = which == KEEP_WIN ? 1u : 2u;
    CHECK(outcome(purr_client_verified_world(c), winner, which == CORRECT_WIN ? 7 : 5));
    CHECK(restore_finish(purr_client_verified_world(c)));
    CHECK(purr_client_view(c).verified_tick == c->verified);
    CHECK(c->ahead == c->verified && events.count == 1);
    CHECK(((const purr_heard *)(const void *)events.bytes)->tick == c->verified - 1u);
    CHECK(cr_show_win(purr_client_verified_world(c), &events, 0));
    c->now += 1.0 / CR_RATE;
    play(c);
    CHECK(c->ahead == c->verified && purr_world_hash(purr_client_world(c)) == purr_world_hash(&replay));
    CHECK(!events.count);
    ok = true;
done:
    purr_client_destroy(c);
    purr_event_log_free(&events);
    purr_world_free(&replay);
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 3 || strcmp(argv[1], "--frames") || strcmp(argv[2], "600")) return 2;
#ifdef PURR_LOCAL_CONSENSUS
    if (argc > 3) return cr_finish_local(argc, argv);
#endif
    if (argc != 3) return 2;
    return check_finish(KEEP_WIN) && check_finish(CORRECT_WIN) && check_finish(REPLAY_WIN)
        && check_finish(REWIND_WIN) ? 0 : 1;
}
