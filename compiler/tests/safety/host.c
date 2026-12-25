// The host of every program in this folder (see ../CMakeLists.txt): it runs a game
// that tries to make the generated C or the engine do something undefined,
// through everything a session does with a world. The game says what it found
// with Debug.Log, and the host says "safety: ran to the end" once everything
// is let go, which is what the test waits for.
//
// A player's hand is made up too, the same every run: a press in the middle of
// the screen that's dragged far off it, then keys and typing, for the views and
// the input that read the devices.
//
//     purrc_safety_<name> [ticks]

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef __wasi__
#include <signal.h>
#endif

#include "game.h"
#include "purr/events.h"
#include "purr/views.h"

#ifdef PURR_SAFETY_THREADS
#include "purr/platform.h"
#endif

#ifndef __wasi__
// abort() ends the program by a signal on Linux and macOS, which CTest counts
// as a crash whatever the program printed: end it with an exit code instead.
static void aborted(const int sig)
{
    (void)sig;
    _Exit(3);
}
#endif

static purr_world world;    // The match
static purr_world before;   // ...as it was a tick ago, sharing its pages, as a client's snapshots do
static purr_world verified; // ...and two ticks ago, standing in for what a server confirmed
static purr_world unpacked;
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_event_log events;
static bool in_match;
static uint32_t frames;

#define WIDTH 640.0f
#define HEIGHT 360.0f


// What the player's hand does on frame `n`, round and round
static void hand(const uint32_t n)
{
    const uint32_t step = n % 16u;
    devices.mouse.position = purr_f2(step == 4u || step == 5u ? 1e9f : step == 6u ? -1e9f : WIDTH * 0.5f, HEIGHT * 0.5f);
    purr_button_set(&devices.mouse.left, step >= 2u && step <= 6u);
    purr_button_set(&devices.keyboard.tab, step == 8u);
    purr_button_set(&devices.keyboard.rightArrow, step == 9u);
    purr_button_set(&devices.keyboard.leftArrow, step == 10u);
    purr_button_set(&devices.keyboard.enter, step == 11u || step == 14u);
    purr_button_set(&devices.keyboard.backspace, step == 13u);
    devices.keyboard.text.count = 0;
    if (step == 12u) { // More digits than a number holds, and a letter past ASCII
        const char *typed = "-99999999999999999999.5e99";
        for (uint32_t i = 0; typed[i] && i + 1u < PURR_TEXT_MAX; i++) devices.keyboard.text.chars[devices.keyboard.text.count++] = (uint8_t)typed[i];
        devices.keyboard.text.chars[devices.keyboard.text.count++] = 0x1F600u;
    }
}

// What local code asked of the session: a match it starts starts, and one it
// leaves or ends is over. The rest needs other machines.
static void requests(void)
{
    purr_session_request request;
    purr_start start;
    while (purr_local_take_request(&local, &request, &start)) {
        if (request.kind == PURR_REQUEST_START) {
            purr_world_start(&world, 1.0f / 60.0f, &start);
            purr_world_copy(&before, &world);
            purr_world_copy(&verified, &world);
            in_match = true;
            purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, true, false, "");
            purr_local_connected(&local);
        } else if (request.kind == PURR_REQUEST_LEAVE || request.kind == PURR_REQUEST_END) {
            if (in_match) purr_local_disconnected(&local, PURR_DISCONNECT_LEFT, NULL);
            in_match = false;
        }
    }
}

static void frame(const float alpha)
{
    hand(frames++);
    purr_pointer_poll(&devices, true);
    purr_views_begin(&views, &devices);
    purr_local_frame_time(&local, 1.0f / 60.0f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
#endif
    purr_local_events(&local, &events);
    purr_frame(in_match ? &world : NULL, in_match ? &before : NULL, alpha, in_match ? &verified : NULL, NULL, 1.0f, &local, &views);
    requests();
#ifndef PURR_HAS_INPUT
    purr_devices_consume(&devices); // No tick samples them: what was pressed is this frame's, as the standard host has it
#endif
}

int main(const int argc, char **argv)
{
#ifdef _WIN32
    // Stopping without the debug C runtime's dialog, which would wait for a click
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#ifndef __wasi__
    signal(SIGABRT, aborted);
#endif
    const int ticks = argc > 1 ? atoi(argv[1]) : 6;
    const purr_jobs *jobs = NULL;
#ifdef PURR_SAFETY_THREADS
    jobs = purr_platform_jobs();
#endif

    purr_local_init(&local);
#ifndef PURR_MAIN_IS_LOCAL
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_copy(&before, &world);
    purr_world_copy(&verified, &world);
    in_match = true;
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, true, false, "");
    purr_local_connected(&local);
#endif
    frame(1.0f);

    bool joined = false;
    for (int tick = 0; tick < ticks; tick++) {
        if (in_match) {
            if (!joined) purr_world_player_joined(&world, purr_player_from_index(0));
            joined = true;
#ifdef PURR_HAS_INPUT
            purr_devices sampled = devices;
            purr_world_set_input(&world, purr_player_from_index(0), purr_input_sample(&sampled, &local));
            purr_devices_consume(&devices);
#endif
            purr_world_copy(&verified, &before);
            purr_world_copy(&before, &world);
            purr_world_tick_events(&world, jobs, &events);
            (void)purr_world_hash(&world);
            if (purr_world_ended(&world)) in_match = false;
        }
        frame(0.25f);
        frame(1.0f);
    }

    // The world as bytes and back, as a player who joins gets it
    if (in_match) {
        const uint32_t size = purr_world_pack(&world, NULL, 0);
        uint8_t *bytes = malloc(size ? size : 1u);
        if (!bytes || purr_world_pack(&world, bytes, size) != size || !purr_world_unpack(&unpacked, bytes, size)
            || purr_world_hash(&unpacked) != purr_world_hash(&world)) {
            fprintf(stderr, "safety: the world didn't come back from its bytes\n");
            return 1;
        }
        free(bytes);
        // ...which goes on as the world does
        purr_world_tick(&unpacked);
        purr_world_tick(&world);
        if (purr_world_hash(&unpacked) != purr_world_hash(&world)) {
            fprintf(stderr, "safety: the world from bytes went another way\n");
            return 1;
        }
    }

    purr_world_free(&unpacked);
    purr_world_free(&verified);
    purr_world_free(&before);
    purr_world_free(&world);
    purr_local_free(&local);
    purr_event_log_free(&events);
    fprintf(stderr, "safety: ran to the end\n");
    return 0;
}
