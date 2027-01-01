// Frames on a thread beside the program's (purr_embed_frame_begin): the match they make is purr_embed_frame's, and what
// the program reads or asks for meanwhile is never the running frame's.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr_test.h"

// embed.purr's, which this doesn't look at
void Seen(const int ticks, const int presses)
{
    (void)ticks;
    (void)presses;
}

void Held(const int note, const int number, const purr_external_ref shape, const purr_external_ref look, const purr_external_ref ding)
{
    (void)note, (void)number, (void)shape, (void)look, (void)ding;
}

#define SPACE 36u // In purr_keyboard's order

static char program[] = "embed";

static purr_embed *start(void)
{
    static char *argv[] = {program, (char *)"--start"};
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
}

static purr_embed_status status_of(purr_embed *e)
{
    purr_embed_status s;
    purr_embed_status_of(e, &s);
    return s;
}

static purr_embed_input space(const bool held)
{
    purr_embed_input in = {0};
    if (held) in.keys[SPACE / 8] |= (uint8_t)(1u << SPACE % 8);
    return in;
}

// One frame, begun and waited for. `each`: every how many frames one is run on this thread instead, 0 for none
static void one_frame(purr_embed *e, const int at, const int each, const float seconds, const purr_embed_input *input)
{
    if (each && at % each == 0) {
        purr_embed_frame(e, seconds, input, 800.0f, 600.0f);
        return;
    }
    PURR_CHECK(purr_embed_frame_begin(e, seconds, input, 800.0f, 600.0f));
    PURR_CHECK(purr_embed_frame_ready(e, true));
}

typedef struct ended { uint32_t tick; uint64_t hash; } ended;

// The match after some frames with keys pressed and commands sent. `each`: as one_frame's, 1 for none beside
static ended play(const int each)
{
    purr_embed *e = start();
    PURR_CHECK(e != NULL);
    if (!e) return (ended){0};
    purr_embed_travel_keep(e, 1.0f);
    const uint32_t bump = purr_game_layout.type_count;
    for (int i = 0; i < 240; i++) {
        const purr_embed_input in = space(i / 7 % 2 == 1);
        one_frame(e, i, each, i % 11 == 0 ? 1.0f / 12.0f : 1.0f / 60.0f, &in);
        uint32_t size;
        PURR_CHECK(purr_embed_view(e, &size) != NULL || i < 4);
        if (i > 10 && i % 9 == 0) {
            const Bump by = {.by = i};
            PURR_CHECK(purr_embed_command(e, bump, 0, 0, &by, sizeof by));
        }
    }
    PURR_CHECK(purr_embed_pause(e, true));
    purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    purr_embed_destroy(e);
    return (ended){t.shown, t.hash};
}

PURR_TEST(embed_beside_makes_the_same_match)
{
    const ended here = play(1), all = play(0), some = play(3); // None of its frames beside, every one, and two of three
    PURR_CHECK(here.tick > 100u && here.hash != 0u);
    PURR_CHECK(all.tick == here.tick && all.hash == here.hash);
    PURR_CHECK(some.tick == here.tick && some.hash == here.hash);
}

PURR_TEST(embed_beside_leaves_what_the_program_reads)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    for (int i = 0; i < 20; i++) purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    int others = 0;
    for (int i = 0; i < 60; i++) {
        if (i == 30) purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f); // And after one on this thread
        uint32_t size = 0, again = 0;
        const uint8_t *packet = purr_embed_view(e, &size);
        PURR_REQUIRE(packet && size);
        if (i % 4 == 0) { // Written again since the frame
            PURR_CHECK(purr_embed_view_again(e));
            packet = purr_embed_view(e, &size);
        }
        uint8_t *was = malloc(size);
        PURR_REQUIRE(was != NULL);
        memcpy(was, packet, size);
        const purr_embed_status before = status_of(e);
        PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 15.0f, NULL, 800.0f, 600.0f));
        // Whether the frame still runs or has returned, it's the one before that's read until it's said to be ready
        if (i % 2) {
            while (!purr_embed_frame_ready(e, false)) {
                PURR_CHECK(purr_embed_view(e, &again) == packet && again == size && memcmp(packet, was, size) == 0);
                PURR_CHECK(status_of(e).predicted_tick == before.predicted_tick);
            }
        } else {
            PURR_CHECK(purr_embed_view(e, &again) == packet && again == size);
            PURR_CHECK(status_of(e).predicted_tick == before.predicted_tick);
            PURR_CHECK(purr_embed_frame_ready(e, true));
        }
        PURR_CHECK(memcmp(packet, was, size) == 0); // Its bytes stay till the next is taken
        PURR_CHECK(status_of(e).predicted_tick > before.predicted_tick);
        const uint8_t *next = purr_embed_view(e, &size);
        PURR_CHECK(next != NULL && next == purr_embed_view(e, &again) && again == size);
        others += next != packet && memcmp(next, was, 32u) != 0;
        free(was);
    }
    PURR_CHECK(others == 60);
    purr_embed_destroy(e);
}

// An editor asks for the match's edits between any two of its frames: that never waits for the one that runs
PURR_TEST(embed_beside_runs_on_as_its_edits_are_asked_for)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    for (int i = 0; i < 10; i++) purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    int went_on = 0; // None if it waited. A fast machine's frames are mostly done by then, so more run until one wasn't
    for (int i = 0; i < 100 || (!went_on && i < 10000); i++) {
        const uint32_t before = status_of(e).predicted_tick;
        PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 15.0f, NULL, 800.0f, 600.0f));
        PURR_CHECK(purr_embed_edits_next(e) == NULL);
        went_on += status_of(e).predicted_tick == before; // Still what it was as the frame began, unless that was done by then
        PURR_CHECK(purr_embed_frame_ready(e, true));
        PURR_CHECK(status_of(e).predicted_tick > before && purr_embed_edits_next(e) == NULL);
    }
    PURR_CHECK(went_on > 0);
    purr_embed_destroy(e);
}

PURR_TEST(embed_beside_keeps_commands_and_waits_for_the_rest)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    for (int i = 0; i < 10; i++) purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    const uint32_t bump = purr_game_layout.type_count;
    for (purr_embed_said line; purr_embed_log_next(e, &line);) {}
    int32_t next = 1, sent = 0;
    for (int i = 0; i < 80; i++) {
        PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
        for (int k = 0; k < 5 && sent < 200; k++) {
            const Bump by = {.by = ++sent};
            PURR_CHECK(purr_embed_command(e, bump, 0, 0, &by, sizeof by));
        }
        purr_embed_travel t;
        const purr_embed_status was = status_of(e);
        switch (i % 5) { // Each of these waits, and finds the match after its frame
        case 0: purr_embed_travel_of(e, &t); break;
        case 1: purr_embed_travel_keep(e, 1.0f); break;
        case 2: PURR_CHECK(purr_embed_view_again(e)); break;
        case 3: PURR_CHECK(purr_embed_pause(e, true) && purr_embed_pause(e, false)); break;
        default: purr_embed_frame(e, 0.0f, NULL, 800.0f, 600.0f); break;
        }
        PURR_CHECK(status_of(e).predicted_tick > was.predicted_tick);
        PURR_CHECK(purr_embed_frame_ready(e, false));
        for (purr_embed_said line; purr_embed_log_next(e, &line);) { // In the order they were sent, none twice or lost
            const char *by = strstr(line.text, "bumped by ");
            if (by) PURR_CHECK(atoi(by + 10) == next++);
        }
    }
    PURR_CHECK(next == 201);
    // One the match can't take is said, since the call that sent it had returned
    PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
    const Bump by = {.by = 1};
    PURR_CHECK(purr_embed_command(e, bump, 0, 0, &by, sizeof by - 1u));
    PURR_CHECK(purr_embed_frame_ready(e, true));
    int said = 0;
    for (purr_embed_said line; purr_embed_log_next(e, &line);) said += strstr(line.text, "did nothing") != NULL;
    PURR_CHECK(said == 1);
    // Left, started again and ended with a frame on its way
    PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0));
    for (int i = 0; i < 3; i++) PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
    purr_embed_destroy(e);
    PURR_CHECK(purr_embed_frame_ready(e, false)); // None begun
    PURR_CHECK(!purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
}

// A tick that a frame on this thread left running beside it (ticksAlongsideViews, in the second of these programs) is the pool's leading thread's too: it
// has ended before a whole frame is given to that thread, which would otherwise wait for itself
PURR_TEST(embed_beside_after_a_tick_that_runs_beside_its_frame)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    for (int i = 0; i < 10; i++) purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    uint32_t tick = status_of(e).predicted_tick;
    const uint32_t first = tick;
    for (int i = 0; i < 200; i++) {
        purr_embed_frame(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
        if (i % 2) for (volatile int k = 0; k < 200000; k++) {} // It may have run by now, and not been taken
        PURR_CHECK(purr_embed_frame_begin(e, 1.0f / 30.0f, NULL, 800.0f, 600.0f));
        PURR_CHECK(purr_embed_frame_ready(e, true));
        const uint32_t now = status_of(e).predicted_tick;
        PURR_CHECK(now > tick);
        tick = now;
    }
    PURR_CHECK(tick - first >= 398u);
    purr_embed_destroy(e);
}
