#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

static int said;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (kind != PURR_DEBUG_ERROR) return;
    said++;
    PURR_CHECK(strstr(text, "view 'Show' kept a Unit that the match no longer has. Keep a copy instead."));
    PURR_CHECK(file && strstr(file, "objects_back_hidden.purr") && line > 0);
}

static purr_local local;
static purr_views views;
static purr_world server, client; // `client`: as the first player's machine has it

static void load(void)
{
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&server, purr_player_from_index(0), &size);
    PURR_REQUIRE(bytes && purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
}

static void frame(const purr_world *w) { purr_frame(w, NULL, 1, w, NULL, 1, &local, &views); }

static void tick(purr_world *w, const Cmd cmd, const bool hears)
{
    purr_event_log events = {0};
    purr_world_set_server_input(w, cmd);
    purr_world_tick_events(w, NULL, &events);
    if (hears) purr_local_events(&local, &events);
    purr_event_log_free(&events);
}

// The number a world has for the one that's hidden and shown, 0 where it hasn't got it
static uint32_t number(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Held(w, e) && purr_get_Held(w, e).kind == 1) return purr_get_Held(w, e).unit.id;
    }
    return 0u;
}

// What the last frame left: what the one that's hidden and the boss had, 0 for one the machine hasn't got. The map has both
// throughout
static void check(const int one, const int boss)
{
    const Ui *ui = &local.Ui;
    PURR_CHECK(ui->hp == one && ui->groupHp == one * 1000 + boss);
    PURR_CHECK(ui->score == 42 && ui->walked == 49000 + one + boss);
    PURR_CHECK(ui->sees == (one > 0) && ui->same == (one > 0));
}

static void packed(void)
{
    static purr_local again;
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size), *twice = malloc(size);
    PURR_REQUIRE(bytes && twice);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
    PURR_CHECK(purr_local_pack(&again, twice, size) == size && memcmp(bytes, twice, size) == 0);
    free(bytes);
    free(twice);
    purr_local_free(&local);
    local = again;
    memset(&again, 0, sizeof again);
}

static void play(const bool pack)
{
    static purr_world guess;
    purr_local_init(&local);
    purr_world_init(&server, 1.0f);
    purr_world_init(&client, 1.0f);
    tick(&server, (Cmd){0}, false);
    load();
    const int one = 100, boss = 510;
    int t = 1;
    frame(&client);
    check(one + t, boss - 10);
    const uint32_t first = number(&client);
    PURR_CHECK(first != 0u);

    // Heard of in an event of its own tick, and kept
    t++;
    tick(&server, (Cmd){.tell = true}, false);
    tick(&client, (Cmd){.tell = true}, true);
    frame(&client);
    check(one + t, boss - 10 * t);
    PURR_CHECK(local.Ui.heardHp == one + t);

    uint32_t others = 0u;
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 2; i++) { // Hidden, and then the others too
            t++;
            tick(&server, (Cmd){.hide = true, .more = i == 1}, false);
            load();
            PURR_CHECK(number(&client) == 0u && number(&server) != 0u);
            frame(&client);
            check(0, boss - 10 * t);
            PURR_CHECK(local.Ui.heardHp == 0);
            if (pack) packed();
        }
        for (int i = 0; i < 3; i++) { // Shown, first without them
            t++;
            tick(&server, (Cmd){.more = i == 0}, false);
            load();
            others += number(&client) != first;
            frame(&client);
            check(one + t, boss - 10 * t);
            PURR_CHECK(local.Ui.heardHp == one + t);
            if (pack) packed();
        }
    }
    PURR_CHECK(others > 0u); // Where it's back it can have another number
    PURR_CHECK(said == 1);

    // Guessed that the boss dies, and it doesn't
    for (int i = 0; i < 3; i++) {
        purr_world_copy(&guess, &client);
        tick(&guess, (Cmd){.kill = true}, false);
        frame(&guess);
        check(one + t + 1, 0);
        tick(&guess, (Cmd){0}, false);
        frame(&guess);
        check(one + t + 2, 0);
        t++;
        tick(&server, (Cmd){0}, false);
        load();
        frame(&client);
        check(one + t, boss - 10 * t);
    }
    PURR_CHECK(said == 1);
    purr_local_free(&local);
    purr_world_free(&server);
    purr_world_free(&client);
    purr_world_free(&guess);
}

// One that's made in a tick that was guessed wrong is the one the same line makes on the server, with what that gives it, as in
// a match that hides nothing (objects_back_test.c)
PURR_TEST(objects_back_hidden_made)
{
    static purr_world guess, was;
    purr_world_init(&was, 1.0f);
    tick(&was, (Cmd){0}, false);
    for (int guessed = 1; guessed < 5; guessed++) {
        for (int made = 1; made < 5; made++) {
            purr_local_init(&local);
            purr_world_copy(&server, &was);
            load();
            purr_world_copy(&guess, &client);
            tick(&guess, (Cmd){.makes = guessed}, false);
            frame(&guess);
            PURR_CHECK(local.Ui.liveHp == guessed && local.Ui.liveSame);
            tick(&server, (Cmd){.makes = made}, false);
            load();
            frame(&client);
            const bool same = guessed == made || (guessed > 2 && made > 2); // (Another line makes another one)
            PURR_CHECK(local.Ui.liveHp == (same ? made : 0) && local.Ui.liveSame == same);
            purr_local_free(&local);
        }
    }
    purr_world_free(&server);
    purr_world_free(&client);
    purr_world_free(&guess);
    purr_world_free(&was);
}

// The other's comes late, and is made first on the server: what's kept is still what was asked for
PURR_TEST(objects_back_hidden_asked)
{
    static purr_world guess, was;
    purr_world_init(&was, 1.0f);
    tick(&was, (Cmd){0}, false);
    for (int first = 0; first < 2; first++) {
        purr_local_init(&local);
        purr_world_copy(&server, &was);
        load();
        purr_world_copy(&guess, &client);
        tick(&guess, (Cmd){.first = first, .second = true}, false);
        frame(&guess);
        PURR_CHECK(local.Ui.asked == 1002 && local.Ui.askedSame);
        tick(&server, (Cmd){.first = !first, .second = true}, false);
        load();
        frame(&client);
        PURR_CHECK(local.Ui.asked == 1002 && local.Ui.askedSame);
        purr_local_free(&local);
    }
    purr_world_free(&server);
    purr_world_free(&client);
    purr_world_free(&guess);
    purr_world_free(&was);
}

PURR_TEST(objects_back_hidden)
{
    purr_debug_log_to(hear);
    play(false);
    purr_debug_log_to(NULL);
}

PURR_TEST(objects_back_hidden_packed)
{
    purr_debug_log_to(hear);
    play(true);
    purr_debug_log_to(NULL);
}
