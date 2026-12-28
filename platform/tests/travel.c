// Time travel (purr/embed.h) and the timeline under it (purr/timeline.h), with
// platform/tests/travel.purr: pausing a match, stepping it a tick at a time,
// showing kept ticks again, recording and replaying it bit for bit, saying
// where a replay goes otherwise, and going on from a tick shown.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr/recording.h"
#include "purr/timeline.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;

// What the views saw at the last frame (travel.purr's Show and Count)
static int seen_steps = -1, seen_jumps = -1, seen_total = -1;
static float seen_x;

void Saw(const int steps, const float x, const int jumps)
{
    seen_steps = steps;
    seen_x = x;
    seen_jumps = jumps;
}

void Totalled(const int total)
{
    seen_total = total;
}

// What the local handler of Bumped heard since `heard_bumps` was last zeroed (travel.purr's Hear): how many, the last
// one's value, what its local state had counted and what the match's total was as its tick left it
static int heard_bumps, heard_by, heard_count, heard_total;

void HeardBump(const int by, const int heard, const int total)
{
    heard_bumps++;
    heard_by = by;
    heard_count = heard;
    heard_total = total;
}

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

// The last frame's packet's EVENTS, as another program reads them: how many it has as predicted and as confirmed,
// with the tick and value of the last
static void packet_events(const purr_embed *e, int *predicted, int *confirmed, uint32_t *tick, int *by)
{
    *predicted = *confirmed = 0;
    uint32_t size = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    if (!p) return;
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return;
        const uint32_t kind = u32_at(p, at), count = u32_at(p, at + 8), bytes = u32_at(p, at + 16);
        const uint8_t *records = p + at + PURR_PACKET_SECTION;
        at += PURR_PACKET_SECTION + bytes;
        if (kind != PURR_PACKET_EVENTS) continue;
        for (uint32_t i = 0, r = 0; i < count; i++) {
            if (u32_at(records, r + 8) == 1u) ++*predicted;
            else ++*confirmed;
            *tick = u32_at(records, r + 12);
            memcpy(by, records + r + PURR_PACKET_EVENT, sizeof *by);
            r += u32_at(records, r);
        }
    }
}

// Takes the last frame's packet, as the other program does: events are kept until one is taken (purr_embed_view)
static void take_packet(const purr_embed *e)
{
    uint32_t size = 0;
    (void)purr_embed_view(e, &size);
}

static char program[] = "travel";

static void sample_none(void *user, const uint32_t tick, void *input)
{
    (void)user, (void)tick, (void)input;
}

enum { KEY_B = 1, KEY_D = 3, KEY_SPACE = 36 };

static purr_embed *start(void)
{
    static char *argv[] = {program, (char *)"--start"};
    seen_steps = seen_jumps = seen_total = -1;
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
}

// `count` frames of a 60th of a second (two frames a tick, at 30 ticks a second), with `input` in each, and each one's
// packet taken, as a host does: its events wait for that
static void frames(purr_embed *e, const int count, const purr_embed_input *input)
{
    for (int i = 0; i < count; i++) {
        purr_embed_frame(e, 1.0f / 60.0f, input, 800.0f, 600.0f);
        uint32_t size = 0;
        purr_embed_view(e, &size);
    }
}

static void hold(purr_embed_input *input, const unsigned key, const bool held)
{
    if (held) input->keys[key / 8] |= (uint8_t)(1u << key % 8);
    else input->keys[key / 8] &= (uint8_t)~(1u << key % 8);
}

static purr_embed_travel travel_of(const purr_embed *e)
{
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    return t;
}

static uint32_t verified(const purr_embed *e)
{
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    return status.verified_tick;
}

static uint32_t bump_type(void)
{
    return purr_game_layout.type_count; // The first type after the layout's: the game's one command
}

PURR_TEST(travel_command_immediately_after_replay_reaches_first_live_frame)
{
    purr_embed *e = start();
    PURR_REQUIRE(e);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, 30, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved && size);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    PURR_REQUIRE(purr_embed_show(e, travel_of(e).last));
    frames(e, 1, NULL);
    purr_embed_replay_end(e);
    PURR_REQUIRE(purr_embed_pause(e, false));
    const Bump value = {.by = 42};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    const uint32_t before = verified(e);
    purr_embed_frame(e, 0.2f, NULL, 800.0f, 600.0f);
    PURR_CHECK(verified(e) > before);
    PURR_CHECK(seen_total == 42);
    frames(e, 10, NULL);
    PURR_CHECK(seen_total == 42);
    free(copy);
    purr_embed_destroy(e);
}

PURR_TEST(travel_is_off_until_kept)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_OFF);
    PURR_CHECK(strstr(t.why, "off") != NULL);
    PURR_CHECK(!purr_embed_pause(e, true));
    PURR_CHECK(!purr_embed_step(e));
    uint32_t size = 7;
    PURR_CHECK(purr_embed_recording(e, &size) == NULL && size == 0);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, 10, NULL);
    t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_LIVE);
    PURR_CHECK(t.why[0] == '\0');
    PURR_CHECK(t.tick_rate == 30u);
    PURR_CHECK(t.last == verified(e)); // Recorded from the tick it was asked at, up to the match's latest
    purr_embed_destroy(e);
}

// Paused, the match runs no tick however many frames come, the views draw its latest tick as it is, and a step
// runs one, with what's held and pressed then; going on, it runs again
PURR_TEST(travel_pauses_and_steps_one_tick)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, 30, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    const uint32_t at = verified(e);
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED);
    PURR_CHECK(!t.background);
    PURR_CHECK(t.shown == at && t.last == at);
    PURR_CHECK(t.can == (PURR_TRAVEL_CAN_PAUSE | PURR_TRAVEL_CAN_BACK | PURR_TRAVEL_CAN_STEP | PURR_TRAVEL_CAN_CONTINUE
                         | PURR_TRAVEL_CAN_SAVE | PURR_TRAVEL_CAN_OPEN));
    char where[64];
    snprintf(where, sizeof where, "Tick %u of %u", (unsigned)at, (unsigned)at);
    PURR_CHECK(strcmp(purr_embed_words(e, PURR_WORDS_TRAVEL), where) == 0);
    PURR_CHECK(purr_embed_words(e, PURR_WORDS_TRAVEL_NOTE)[0] == '\0');
    const int steps = seen_steps;
    PURR_CHECK(steps > 0);
    purr_embed_input input = {0};
    hold(&input, KEY_D, true);
    frames(e, 60, &input); // A second of frames: no tick
    PURR_CHECK(verified(e) == at);
    PURR_CHECK(seen_steps == steps);
    PURR_CHECK(travel_of(e).last == at);
    const float x = seen_x;
    hold(&input, KEY_SPACE, true); // Pressed while paused: the step's tick has it
    frames(e, 1, &input);
    hold(&input, KEY_SPACE, false);
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, &input);
    PURR_CHECK(verified(e) == at + 1u);
    t = travel_of(e);
    PURR_CHECK(t.last == at + 1u && t.shown == at + 1u);
    PURR_CHECK(seen_steps == steps + 1); // The latest tick, not blended with the one before
    PURR_CHECK(seen_x > x);
    PURR_CHECK(seen_jumps == 1);
    frames(e, 10, &input);
    PURR_CHECK(verified(e) == at + 1u);
    // A command sent while paused is in the step's tick
    const Bump value = {.by = 42};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, NULL);
    PURR_CHECK(verified(e) == at + 2u);
    PURR_CHECK(seen_total == 42);
    for (int i = 0; i < 4; i++) {
        PURR_CHECK(purr_embed_step(e));
        frames(e, 1, NULL);
    }
    PURR_CHECK(verified(e) == at + 6u);
    PURR_CHECK(seen_steps == steps + 6);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 30, NULL);
    PURR_CHECK(verified(e) >= at + 6u + 14u && verified(e) <= at + 6u + 16u); // Half a second of ticks, no burst
    PURR_CHECK(travel_of(e).state == PURR_TRAVEL_LIVE);
    PURR_CHECK(travel_of(e).can == (PURR_TRAVEL_CAN_PAUSE | PURR_TRAVEL_CAN_SAVE | PURR_TRAVEL_CAN_OPEN));
    PURR_CHECK(!purr_embed_step(e)); // Steps are for a paused match
    purr_embed_destroy(e);
}

// A match paused before its first tick (it starts with this machine's own player, a frame or two after it was made)
// and stepped at once: the step is the match's first tick, in the frame that can run it, and one tick however many
// frames the start took and however often it was asked for meanwhile. `before` frames pass before the pause.
static void steps_from_the_start(const int before)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, before, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    PURR_REQUIRE(verified(e) == 0u);
    PURR_REQUIRE(purr_embed_step(e));
    int took = 0;
    while (verified(e) == 0u && took < 10) {
        frames(e, 1, NULL);
        took++;
        if (took == 1 && before == 0) PURR_CHECK(purr_embed_step(e)); // Asked again while it waits: still one
    }
    PURR_CHECK(verified(e) == 1u);
    PURR_CHECK(took >= 1 && took <= 4);
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED && t.last == 1u && t.shown == 1u);
    PURR_CHECK(seen_steps == 0); // The world after one tick, as the views drew it
    frames(e, 60, NULL); // ...and no more: it's paused
    PURR_CHECK(verified(e) == 1u && seen_steps == 0);
    for (uint32_t i = 2; i <= 4; i++) { // From there a step is a frame, as anywhere
        PURR_REQUIRE(purr_embed_step(e));
        frames(e, 1, NULL);
        PURR_CHECK(verified(e) == i);
    }
    frames(e, 10, NULL);
    PURR_CHECK(verified(e) == 4u);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 30, NULL);
    PURR_CHECK(verified(e) >= 4u + 14u && verified(e) <= 4u + 16u);
    purr_embed_destroy(e);
}

PURR_TEST(travel_a_step_before_the_first_tick_is_the_first_tick)
{
    steps_from_the_start(0); // Paused before any frame
    steps_from_the_start(1); // ...and in the frames the match's start takes
}

// A match paused before it began and never stepped stays at no tick, and begins when it goes on
PURR_TEST(travel_a_pause_before_the_first_tick_holds_it)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 10.0f);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 60, NULL);
    PURR_CHECK(verified(e) == 0u);
    PURR_CHECK(travel_of(e).state == PURR_TRAVEL_PAUSED && travel_of(e).last == 0u);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 30, NULL);
    PURR_CHECK(verified(e) >= 10u && verified(e) <= 16u);
    purr_embed_destroy(e);
}

// A kept tick shows again as it was: its world's hash, and what the views drew of it. Ticks before those kept are
// made again from the start. The match's own local state is left as it was, and what's pressed on another tick's
// picture never reaches the match.
PURR_TEST(travel_shows_kept_ticks_again)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 0.5f); // 15 ticks kept
    frames(e, 4, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    const uint32_t from = travel_of(e).last;
    uint64_t hashes[64];
    int steps_at[64];
    float x_at[64];
    purr_embed_input input = {0};
    hold(&input, KEY_D, true);
    for (uint32_t i = 0; i < 40; i++) {
        const purr_embed_travel t = travel_of(e);
        PURR_REQUIRE(t.shown == from + i);
        hashes[i] = t.hash;
        steps_at[i] = seen_steps;
        x_at[i] = seen_x;
        PURR_REQUIRE(purr_embed_step(e));
        frames(e, 1, i % 3 ? &input : NULL);
    }
    const uint32_t last = travel_of(e).last;
    PURR_CHECK(last == from + 40u);
    PURR_CHECK(travel_of(e).kept == last - 14u);
    const int total = seen_total;
    // Back through the kept ticks, and on before them, made again from the start
    for (uint32_t i = 0; i < 40; i++) {
        const uint32_t tick = from + 39u - i;
        PURR_REQUIRE(purr_embed_show(e, tick));
        hold(&input, KEY_B, i == 5u); // B down on an old tick's picture: its Bump goes nowhere
        frames(e, 1, &input);
        const purr_embed_travel t = travel_of(e);
        PURR_CHECK(t.shown == tick);
        PURR_CHECK(t.hash == hashes[tick - from]);
        PURR_CHECK(seen_steps == steps_at[tick - from]);
        PURR_CHECK(seen_x == x_at[tick - from]);
    }
    PURR_CHECK(!purr_embed_show(e, last + 1u));
    PURR_CHECK(!purr_embed_show(e, travel_of(e).first - 1u));
    PURR_CHECK(verified(e) == last); // Shown, the match ran nothing
    hold(&input, KEY_B, false);
    PURR_REQUIRE(purr_embed_show(e, last));
    frames(e, 1, NULL);
    PURR_CHECK(seen_total == total);
    // Steps from a tick shown go through the kept ones to the latest, then the match runs its next
    PURR_REQUIRE(purr_embed_show(e, last - 2u));
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, NULL);
    PURR_CHECK(travel_of(e).shown == last - 1u && verified(e) == last);
    PURR_REQUIRE(purr_embed_step(e));
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, NULL);
    PURR_CHECK(travel_of(e).shown == last + 1u && verified(e) == last + 1u);
    // Going on from a tick shown goes on from the latest: the match's, with nothing of the old tick's B
    PURR_REQUIRE(purr_embed_show(e, from + 3u));
    frames(e, 1, NULL);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 20, NULL);
    PURR_CHECK(verified(e) >= last + 10u);
    PURR_CHECK(seen_total == total);
    purr_embed_destroy(e);
}

// The ticks shown are heard: what each sent reaches the local handlers of the frames that show it, which read the
// match as that tick left it and count in a local state of their own, and the packet's EVENTS, once as predicted
// and once as confirmed. A tick shown again says nothing again; ticks come past going on are each heard, in order;
// a tick gone back to is heard alone; and a recording's ticks are heard as it plays.
PURR_TEST(travel_shown_ticks_are_heard)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 0.5f); // 15 ticks kept
    frames(e, 10, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    const uint32_t from = travel_of(e).last;
    heard_bumps = 0;
    // 40 steps, a Bump in the ticks that make the worlds after from + 6, + 21 and + 31 ticks
    for (int i = 0; i < 40; i++) {
        if (i == 5 || i == 20 || i == 30) {
            const Bump value = {.by = i};
            PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
        }
        PURR_REQUIRE(purr_embed_step(e));
        frames(e, 1, NULL);
    }
    PURR_CHECK(heard_bumps == 3 && heard_count == 3 && heard_total == 55); // The match's own local handlers, live
    const uint32_t last = travel_of(e).last;
    PURR_REQUIRE(last == from + 40u);
    int predicted, confirmed, by = 0;
    uint32_t tick = 0;

    take_packet(e);

    // Back before the ticks kept, to the world the first Bump's tick made
    heard_bumps = 0;
    PURR_REQUIRE(purr_embed_show(e, from + 6u));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 1 && heard_by == 5);
    PURR_CHECK(heard_count == 1);  // The first its local state heard: not the match's, which had heard three
    PURR_CHECK(heard_total == 5);  // The match as that tick left it
    packet_events(e, &predicted, &confirmed, &tick, &by);
    PURR_CHECK(predicted == 1 && confirmed == 1 && by == 5);
    PURR_CHECK(tick == from + 5u); // The tick that sent it: the one that made the world shown
    frames(e, 3, NULL); // Shown again: said once
    PURR_CHECK(heard_bumps == 1);
    packet_events(e, &predicted, &confirmed, &tick, &by);
    PURR_CHECK(predicted == 0 && confirmed == 0);
    PURR_CHECK(travel_of(e).hash != 0 && seen_total == 5);

    // The tick before it sent nothing; a step on from it hears the Bump again
    PURR_REQUIRE(purr_embed_show(e, from + 5u));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 1 && seen_total == 0);
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 2 && heard_by == 5 && heard_count == 2 && seen_total == 5);
    // Steps on, each tick heard as it's come to
    for (uint32_t at = from + 7u; at <= from + 21u; at++) {
        PURR_CHECK(heard_bumps == 2);
        PURR_REQUIRE(purr_embed_step(e));
        frames(e, 1, NULL);
    }
    PURR_CHECK(travel_of(e).shown == from + 21u);
    PURR_CHECK(heard_bumps == 3 && heard_by == 20 && heard_total == 25);
    // Several ticks on at once: those come past are heard too
    take_packet(e);
    PURR_REQUIRE(purr_embed_show(e, from + 39u));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 4 && heard_by == 30 && heard_total == 55 && seen_total == 55);
    packet_events(e, &predicted, &confirmed, &tick, &by);
    PURR_CHECK(predicted == 1 && confirmed == 1 && by == 30 && tick == from + 30u);
    // Back: the tick landed on alone, which sent nothing here, and then one that did
    PURR_REQUIRE(purr_embed_show(e, from + 25u));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 4);
    PURR_REQUIRE(purr_embed_show(e, from + 21u));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 5 && heard_by == 20);
    PURR_CHECK(verified(e) == last); // The match ran nothing meanwhile

    // The match's own local state heard none of that: its next Bump is its fourth
    PURR_REQUIRE(purr_embed_show(e, last));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 5);
    const Bump one = {.by = 1};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &one, sizeof one));
    PURR_REQUIRE(purr_embed_step(e));
    frames(e, 1, NULL);
    PURR_CHECK(heard_bumps == 6 && heard_by == 1 && heard_count == 4 && heard_total == 56);

    // A recording of it, played: its four Bumps, in order, each with the match as its tick left it
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    free(copy);
    take_packet(e);
    heard_bumps = 0;
    int packets = 0, order = 0;
    static const int bys[4] = {5, 20, 30, 1}, totals[4] = {5, 25, 55, 56};
    PURR_REQUIRE(purr_embed_pause(e, false));
    for (uint32_t frame = 0; frame < 2u * (last + 1u) + 20u; frame++) {
        const int before = heard_bumps;
        frames(e, 1, NULL);
        if (heard_bumps == before) continue;
        PURR_REQUIRE(heard_bumps == before + 1 && before < 4);
        order += heard_by == bys[before] && heard_total == totals[before];
        packet_events(e, &predicted, &confirmed, &tick, &by);
        packets += predicted == 1 && confirmed == 1 && by == bys[before] && tick + 1u == travel_of(e).shown;
    }
    PURR_CHECK(!travel_of(e).playing && travel_of(e).shown == last + 1u);
    PURR_CHECK(heard_bumps == 4 && order == 4 && packets == 4);
    PURR_CHECK(travel_of(e).differs == 0 && travel_of(e).checked == last + 1u);
    purr_embed_destroy(e);
}

// Each of the match's ticks' hashes, from first to last, as the match made them
static uint32_t live_hashes(purr_embed *e, uint64_t *out, const uint32_t room)
{
    const purr_embed_travel t = travel_of(e);
    uint32_t n = 0;
    for (uint32_t tick = t.first; tick <= t.last && n < room; tick++) {
        if (!purr_embed_show(e, tick)) return 0;
        out[n++] = travel_of(e).hash;
    }
    return n;
}

// Plays a few seconds of a match with input and commands, B's from the views among them
static void play(purr_embed *e)
{
    purr_embed_input input = {0};
    for (int i = 0; i < 180; i++) {
        hold(&input, KEY_D, i % 40 < 25);
        hold(&input, KEY_SPACE, i % 17 == 0);
        hold(&input, KEY_B, i % 50 == 10);
        if (i % 30 == 7) {
            const Bump value = {.by = i};
            PURR_CHECK(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
        }
        frames(e, 1, &input);
    }
}

// A recording replays bit for bit: every tick's world has the hash the match's had, inputs, joins and commands
// in it; from bytes that are only a copy, as a tester's would be
PURR_TEST(travel_records_and_replays_bit_for_bit)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    play(e);
    PURR_CHECK(seen_total > 0);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    static uint64_t hashes[512];
    const uint32_t count = live_hashes(e, hashes, 512);
    PURR_REQUIRE(count > 80u);
    const purr_embed_travel live = travel_of(e);
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_REPLAY);
    PURR_CHECK(t.first == live.first && t.last == live.last);
    PURR_CHECK(t.shown == t.first && !t.playing && !t.other_build);
    PURR_CHECK(t.hash == hashes[0]);
    // Played at its tick rate, a tick every two frames, each checked as it's made
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 2 * (int)count + 10, NULL);
    t = travel_of(e);
    PURR_CHECK(!t.playing && t.shown == t.last);
    PURR_CHECK(t.checked == t.last);
    PURR_CHECK(t.differs == 0 && t.unreadable == 0);
    for (uint32_t i = 0; i < count; i++) {
        PURR_REQUIRE(purr_embed_show(e, t.first + i));
        PURR_CHECK(travel_of(e).hash == hashes[i]);
    }
    // Stepped, and shown out of order: the same worlds
    PURR_REQUIRE(purr_embed_show(e, t.first + 3u));
    PURR_REQUIRE(purr_embed_step(e));
    PURR_CHECK(travel_of(e).hash == hashes[4]);
    PURR_CHECK(!purr_embed_show(e, t.last + 1u));
    frames(e, 1, NULL);
    PURR_CHECK(seen_steps >= 0);
    // Back to the match, paused where it was
    purr_embed_replay_end(e);
    frames(e, 1, NULL);
    t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED);
    PURR_CHECK(t.last == live.last);
    purr_embed_destroy(e);

    // ...and in another embed, in no match, as a tester's recording opens on another machine
    e = start();
    PURR_REQUIRE(e != NULL);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    frames(e, 2, NULL);
    PURR_CHECK(strstr(travel_of(e).why, "no match") != NULL);
    PURR_REQUIRE(purr_embed_replay(e, copy, size)); // Time travel off: a recording still shows
    for (uint32_t i = 0; i < count; i++) {
        PURR_REQUIRE(purr_embed_show(e, live.first + i));
        PURR_CHECK(travel_of(e).hash == hashes[i]);
    }
    frames(e, 1, NULL);
    PURR_CHECK(seen_total >= 0); // The views drew it, with no match of this machine's
    free(copy);
    purr_embed_destroy(e);
}

// The bytes of record `index` in a recording: past its head, first world and count, as timeline.c lays them out
static uint8_t *record_in(uint8_t *recording, const uint32_t size, const uint32_t index, uint32_t *record_size)
{
    uint32_t at = 8u + 4u + 8u + 32u + 4u + 4u + 4u + 4u;
    uint32_t n;
    for (int i = 0; i < 3; i++) { // Its layout, its first world, and that world as its layout has it
        memcpy(&n, recording + at, 4);
        at += 4u + n;
    }
    uint32_t count;
    memcpy(&count, recording + at, 4);
    at += 4u;
    for (uint32_t i = 0; i < count && at + 4u <= size; i++) {
        memcpy(&n, recording + at, 4);
        if (i == index) {
            *record_size = n;
            return recording + at + 4u;
        }
        at += 4u + n;
    }
    return NULL;
}

// A recording written as its match ran (purr/recording.h: a server's, a standard host's --record-match) is shown the
// same way, its frames drawn from the side of the machine that recorded it: the same head, then its records with no
// count before them, to a size of 0, or to the end of the bytes where its host stopped
PURR_TEST(travel_shows_a_recording_written_as_the_match_ran)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    play(e);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    static uint64_t hashes[512];
    const uint32_t count = live_hashes(e, hashes, 512);
    PURR_REQUIRE(count > 80u);
    const purr_embed_travel live = travel_of(e);
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    purr_embed_destroy(e);
    // The saved one as a file written tick by tick has it: its version, no count of records, and the size of 0 that
    // ends it where the saved one counts its jumps (none here)
    uint32_t n = 0, jumps = 1;
    uint8_t *first = record_in(copy, size, 0, &n);
    PURR_REQUIRE(first != NULL);
    memcpy(&jumps, copy + size - 4u, 4);
    PURR_REQUIRE(jumps == 0u);
    const uint32_t version = PURR_RECORDING_STREAMED;
    memcpy(copy + 8, &version, 4);
    uint8_t *counted = first - 8u;
    memmove(counted, counted + 4u, (size_t)(copy + size - counted) - 4u);
    size -= 4u;

    e = start();
    PURR_REQUIRE(e != NULL);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    frames(e, 2, NULL);
    for (uint32_t cut = 0; cut <= 4u; cut += 4u) { // Closed, then as one never closed
        PURR_REQUIRE(purr_embed_replay(e, copy, size - cut));
        const purr_embed_travel t = travel_of(e);
        PURR_CHECK(t.state == PURR_TRAVEL_REPLAY && t.first == live.first && t.last == live.last && !t.other_build);
        for (uint32_t i = 0; i < count; i++) {
            PURR_REQUIRE(purr_embed_show(e, t.first + i));
            PURR_CHECK(travel_of(e).hash == hashes[i]);
        }
        frames(e, 1, NULL); // The views drew its last tick, with no match of this machine's
        PURR_CHECK(travel_of(e).differs == 0 && travel_of(e).unreadable == 0 && travel_of(e).checked == t.last);
        purr_embed_replay_end(e);
    }
    // Its last record cut short: the ticks before it
    PURR_REQUIRE(purr_embed_replay(e, copy, size - 4u - 3u));
    PURR_CHECK(travel_of(e).last == live.last - 1u);
    purr_embed_replay_end(e);
    free(copy);
    purr_embed_destroy(e);
}

// A replay says the first tick whose world isn't the recording's, with both hashes, and goes on from it; a
// recording of another layout, or cut short, isn't taken, saying why
PURR_TEST(travel_replay_says_where_it_differs)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    play(e);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    const uint32_t first = travel_of(e).first;
    // The hash the server's world had after tick 40, in its record (the frame's first 8 bytes, past tick and size)
    uint32_t record_size = 0;
    uint8_t *record = record_in(copy, size, 40, &record_size);
    PURR_REQUIRE(record != NULL && record_size > 16u);
    uint64_t expected;
    memcpy(&expected, record + 8, 8);
    record[8] ^= 1u;
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    PURR_REQUIRE(purr_embed_show(e, travel_of(e).last));
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.differs == first + 41u);
    PURR_CHECK(t.expected == (expected ^ 1u));
    PURR_CHECK(strstr(purr_embed_words(e, PURR_WORDS_TRAVEL_NOTE), "gives a different result in this build") != NULL);
    PURR_CHECK(strncmp(purr_embed_words(e, PURR_WORDS_TRAVEL), "Recording: tick ", 16) == 0);
    PURR_CHECK((travel_of(e).can & (PURR_TRAVEL_CAN_SAVE | PURR_TRAVEL_CAN_CONTINUE)) == 0u);
    PURR_CHECK(t.got == expected);
    PURR_CHECK(t.unreadable == 0);
    PURR_CHECK(t.checked == t.last); // It went on past it
    purr_embed_replay_end(e);

    record[8] ^= 1u;
    // Another layout's hash: the recording says its layout, so its worlds are carried over by name (here to the same
    // fields) and its ticks run unchecked, where a recording without one was refused (travel_layout.c has a real one)
    copy[8 + 4] ^= 1u;
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    PURR_CHECK(travel_of(e).other_build == 2u);
    PURR_REQUIRE(purr_embed_show(e, travel_of(e).last));
    t = travel_of(e);
    PURR_CHECK(t.differs == 0 && t.unreadable == 0 && t.checked == t.first);
    purr_embed_replay_end(e);
    copy[8 + 4] ^= 1u;
    PURR_CHECK(!purr_embed_replay(e, copy, size - 3u));
    PURR_CHECK(strstr(travel_of(e).refused, "cut short") != NULL);
    // ...which a program's window says as it is: Unity's never showed it
    PURR_CHECK(strncmp(purr_embed_words(e, PURR_WORDS_TRAVEL_NOTE), "The recording wasn't shown: ", 28) == 0);
    PURR_CHECK(!purr_embed_replay(e, copy, 20u));
    PURR_CHECK(purr_embed_replay(e, copy, size));
    PURR_CHECK(travel_of(e).refused[0] == '\0');
    free(copy);
    purr_embed_destroy(e);
}

// For platform/tests/travel_layout.c, a build of this game laid out otherwise (PURR_TRAVEL_RECORDING, set by ctest):
// the recording shown, and beside it what the views drew of its first tick, of `middle` and of its last
static void leave_recording(purr_embed *e, const uint8_t *bytes, const uint32_t size, const uint32_t middle)
{
    const char *path = getenv("PURR_TRAVEL_RECORDING");
    if (!path) return;
    FILE *f = fopen(path, "wb");
    PURR_REQUIRE(f != NULL);
    PURR_CHECK(fwrite(bytes, 1, size, f) == size);
    fclose(f);
    char said[1100];
    snprintf(said, sizeof said, "%s.txt", path);
    f = fopen(said, "w");
    PURR_REQUIRE(f != NULL);
    const purr_embed_travel t = travel_of(e);
    const uint32_t ticks[3] = {t.first, middle, t.last};
    for (int i = 0; i < 3; i++) {
        PURR_REQUIRE(purr_embed_show(e, ticks[i]));
        seen_steps = seen_jumps = seen_total = -1;
        seen_x = 0.0f;
        frames(e, 1, NULL);
        uint32_t bits;
        memcpy(&bits, &seen_x, sizeof bits);
        fprintf(f, "%u %d %u %d %d\n", (unsigned)ticks[i], seen_steps, (unsigned)bits, seen_jumps, seen_total);
    }
    fclose(f);
}

// Going on from a tick shown: the match goes back there, the ticks after it let go, a command applied after it
// doesn't come again, and the recording, which goes on from there, replays bit for bit
PURR_TEST(travel_continues_from_a_tick_shown)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    frames(e, 40, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    const uint32_t back = travel_of(e).last;
    const uint64_t back_hash = travel_of(e).hash;
    const int back_steps = seen_steps;
    PURR_REQUIRE(purr_embed_pause(e, false));
    const Bump value = {.by = 1000};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    frames(e, 40, NULL);
    PURR_CHECK(seen_total == 1000);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    const uint32_t ahead = travel_of(e).last;
    PURR_REQUIRE(purr_embed_show(e, back));
    frames(e, 1, NULL);
    PURR_CHECK(seen_total == 0);
    PURR_REQUIRE(purr_embed_continue(e));
    frames(e, 1, NULL);
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_LIVE);
    PURR_CHECK(t.last <= back + 1u); // The ticks after it are gone
    PURR_CHECK(seen_total == 0);     // ...and the Bump with them, which doesn't come again
    PURR_CHECK(seen_steps <= back_steps + 1);
    PURR_CHECK(verified(e) >= ahead); // The server's count of ticks goes on
    frames(e, 60, NULL);
    PURR_CHECK(seen_total == 0);
    const Bump again = {.by = 3};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &again, sizeof again));
    frames(e, 20, NULL);
    PURR_CHECK(seen_total == 3); // A command sent after it goes in once
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    static uint64_t hashes[512];
    const uint32_t count = live_hashes(e, hashes, 512);
    PURR_REQUIRE(count > 0);
    PURR_REQUIRE(purr_embed_show(e, back));
    PURR_CHECK(travel_of(e).hash != back_hash); // Its commands are the match's as it went back: a jump
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    t = travel_of(e);
    for (uint32_t i = 0; i < count; i++) {
        PURR_REQUIRE(purr_embed_show(e, t.first + i));
        PURR_CHECK(travel_of(e).hash == hashes[i]);
    }
    t = travel_of(e);
    PURR_CHECK(t.differs == 0 && t.unreadable == 0 && t.checked == t.last);
    leave_recording(e, copy, size, back);
    free(copy);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// Another machine in the embed's match: the game's own network (purr/network.h), a loopback here

static purr_loopback *guest_net;
static double guest_now;

static bool guest_host(void *self, purr_transport *out)
{
    (void)self;
    *out = purr_loopback_endpoint(guest_net, 1);
    return true;
}

static bool guest_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self, (void)address, (void)out, (void)server;
    return false;
}

static void guest_address(void *self, char *out, const size_t size)
{
    (void)self;
    snprintf(out, size, "loopback");
}

static const purr_network guest_network = {.host = guest_host, .join = guest_join, .address = guest_address};

// `count` frames of the embed, and of the other machine's session beside it
static void both(purr_embed *e, purr_session *guest, const int count)
{
    for (int i = 0; i < count; i++) {
        guest_now += 1.0 / 60.0;
        purr_loopback_set_time(guest_net, guest_now);
        frames(e, 1, NULL);
        purr_session_update(guest, guest_now);
    }
}

static const purr_world *guest_verified(const purr_session *guest)
{
    return purr_session_view(guest).verified;
}

// With another machine in the match, a pause never stops it: the match goes on behind the tick shown, and going
// on shows its latest. A machine joining a paused match finds it going. Going on from a tick shown takes the other
// machine back too.
PURR_TEST(travel_never_stops_a_match_for_other_machines)
{
    guest_net = purr_loopback_create(3);
    guest_now = 0.0;
    purr_network_set(&guest_network);
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_none});
    purr_timeline *history = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 512});
    PURR_REQUIRE(history);
    const purr_session_recorder recorder = purr_timeline_recorder(history);
    purr_session_record(guest, &recorder);
    both(e, guest, 20);
    PURR_REQUIRE(purr_embed_pause(e, true)); // Nobody else in it: a pause
    both(e, guest, 2);
    const uint32_t paused_at = verified(e);
    PURR_CHECK(!travel_of(e).background);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0));
    both(e, guest, 2);
    purr_session_join(guest, purr_loopback_endpoint(guest_net, 2), purr_loopback_address(1), guest_now);
    both(e, guest, 60);
    PURR_REQUIRE(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED); // The match went on for it
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED && t.background);
    PURR_CHECK(t.shown == paused_at); // ...behind the tick shown
    PURR_CHECK(verified(e) > paused_at + 20u);
    const int shown_steps = seen_steps;
    both(e, guest, 60);
    PURR_CHECK(seen_steps == shown_steps);
    PURR_CHECK(verified(e) > paused_at + 45u);
    PURR_CHECK(purr_session_status_of(guest).client.verified_tick + 10u >= verified(e));
    // What the match sends behind the tick shown, its own local handlers hear; the packets, which show that tick, don't
    const Bump quiet = {.by = 0};
    heard_bumps = 0;
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &quiet, sizeof quiet));
    int in_packets = 0;
    for (int i = 0; i < 20; i++) {
        int predicted, confirmed, by = 0;
        uint32_t tick = 0;
        both(e, guest, 1);
        packet_events(e, &predicted, &confirmed, &tick, &by);
        in_packets += predicted + confirmed;
    }
    PURR_CHECK(heard_bumps == 1 && in_packets == 0);
    PURR_REQUIRE(purr_embed_step(e)); // Through the ticks kept, as the match goes on by itself
    both(e, guest, 1);
    PURR_CHECK(travel_of(e).shown == paused_at + 1u);
    PURR_CHECK(seen_steps == 0); // The tick the other machine's player came in at, which its walker drew last
    // A Bump while it goes on, then back to before it
    PURR_REQUIRE(purr_embed_pause(e, false));
    both(e, guest, 2);
    PURR_CHECK(travel_of(e).state == PURR_TRAVEL_LIVE);
    const uint32_t back = travel_of(e).last;
    purr_session_keep_differences(guest, true);
    const Bump value = {.by = 500};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    both(e, guest, 40);
    PURR_REQUIRE(guest_verified(guest) && guest_verified(guest)->Score.total == 500);
    PURR_REQUIRE(purr_embed_pause(e, true));
    PURR_REQUIRE(purr_embed_show(e, back));
    PURR_REQUIRE(purr_embed_continue(e));
    both(e, guest, 60);
    PURR_CHECK(seen_total == 0);
    PURR_REQUIRE(guest_verified(guest) != NULL);
    PURR_CHECK(guest_verified(guest)->Score.total == 0); // It went back too
    PURR_CHECK(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_session_status_of(guest).client.verified_tick + 10u >= verified(e));
    const purr_client_status status = purr_session_status_of(guest).client;
    PURR_CHECK(status.resyncs == 0 && status.world_resends == 1);
    purr_client_difference difference;
    PURR_CHECK(!purr_session_difference_of(guest, &difference));
    PURR_CHECK(purr_timeline_first(history) == back);
    const uint32_t last = purr_timeline_last(history);
    PURR_REQUIRE(last > back && last <= travel_of(e).last);
    PURR_REQUIRE(purr_embed_pause(e, true));
    PURR_REQUIRE(purr_embed_show(e, last));
    PURR_CHECK(travel_of(e).hash == purr_game_api.hash_world(purr_timeline_world(history, last)));
    purr_embed_destroy(e);
    purr_session_destroy(guest);
    purr_timeline_destroy(history);
    purr_network_set(NULL);
    purr_loopback_destroy(guest_net);
}

// The embed's machine joins a match another machine runs: through endpoint 2, to the match at 1
static bool away_host(void *self, purr_transport *out)
{
    (void)self;
    *out = purr_loopback_endpoint(guest_net, 3); // Its own first match, which it leaves
    return true;
}

// A game's network's addresses are its own kind (purr_network_match_join): the loopback's under them
static purr_transport away_inner;

static void away_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    away_inner.send(away_inner.self, purr_loopback_address(to.host), data, size);
}

static uint32_t away_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    const uint32_t size = away_inner.receive(away_inner.self, from, data, capacity);
    if (size) from->kind = PURR_ADDRESS_NETWORK;
    return size;
}

static bool away_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self, (void)address;
    away_inner = purr_loopback_endpoint(guest_net, 2);
    *out = (purr_transport){.send = away_send, .receive = away_receive};
    *server = purr_loopback_address(1);
    return true;
}

static const purr_network away_network = {.host = away_host, .join = away_join, .address = guest_address};

// A match another machine runs, in a game that hides nothing, is recorded here from what this machine is sent: every
// tick since it came in, each world the server's; a pause shows a tick while the match goes on, recorded behind it;
// its ticks show again with what each sent, those before the ones kept made again; it isn't this machine's to take
// back; and its recording, saved here, replays bit for bit
PURR_TEST(travel_records_another_machines_match)
{
    guest_net = purr_loopback_create(3);
    guest_now = 0.0;
    purr_network_set(&away_network);
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_none});
    purr_session_start(host, NULL, guest_now);
    purr_session_open(host, purr_loopback_endpoint(guest_net, 1));
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 1.0f); // 30 ticks kept
    both(e, host, 5);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_JOIN, "loopback", 8));
    static uint64_t host_hashes[1024];
    #define BOTH_NOTING(count) \
        for (int n = 0; n < (count); n++) { \
            both(e, host, 1); \
            const uint32_t at = purr_session_status_of(host).client.verified_tick; \
            if (at < 1024u) host_hashes[at] = purr_game_api.hash_world(purr_session_server_world(host)); \
        }
    BOTH_NOTING(90);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && !status.server);
    purr_embed_travel t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_LIVE && t.followed == 3u && t.why[0] == '\0');
    PURR_CHECK(t.last == verified(e)); // Up to the latest tick it had confirmed...
    const uint32_t first = t.first;
    PURR_CHECK(first > 0u && t.kept == t.last - 29u && t.kept > first); // ...from where it came in
    // A Bump, which the other machine's match takes
    const Bump value = {.by = 7};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    BOTH_NOTING(20);
    PURR_CHECK(seen_total == 7);
    PURR_REQUIRE(purr_embed_pause(e, true));
    BOTH_NOTING(1);
    t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED && t.background && t.followed == 3u);
    const uint32_t held = t.shown;
    PURR_CHECK(held == t.last);
    const int steps = seen_steps;
    BOTH_NOTING(60); // The match goes on behind the tick shown, recorded as it does
    PURR_CHECK(verified(e) > held + 20u);
    t = travel_of(e);
    PURR_CHECK(t.shown == held && t.last == verified(e) && t.first == first);
    PURR_CHECK(seen_steps == steps);
    PURR_CHECK(purr_session_status_of(host).client.state == PURR_SESSION_CONNECTED);
    // Back through its ticks to where this machine came in, those before the ones kept made again from there: each the
    // server's world, and the Bump's tick heard where it's landed on
    heard_bumps = 0;
    uint32_t bumped = 0;
    int before = 7, same = 0, in_packets = 0;
    for (uint32_t tick = held; tick >= first && tick <= held; tick--) {
        PURR_REQUIRE(purr_embed_show(e, tick));
        BOTH_NOTING(1);
        t = travel_of(e);
        same += t.shown == tick && t.hash == host_hashes[tick];
        if (seen_total != before) {
            bumped = tick + 1u; // The world before it: the one after has the Bump
            before = seen_total;
        }
        int predicted, confirmed, by = 0;
        uint32_t sent = 0;
        packet_events(e, &predicted, &confirmed, &sent, &by);
        in_packets += predicted == 1 && confirmed == 1 && by == 7 && sent + 1u == tick;
    }
    PURR_CHECK(same == (int)(held - first + 1u));
    PURR_CHECK(bumped > first && bumped <= held && before == 0);
    PURR_CHECK(heard_bumps == 1 && heard_by == 7 && heard_total == 7 && in_packets == 1);
    PURR_CHECK(!purr_embed_show(e, first - 1u)); // Nothing from before it came in
    // On a step at a time, each tick heard as it's come to; at the latest, the match steps by itself
    PURR_REQUIRE(purr_embed_show(e, bumped - 1u));
    BOTH_NOTING(1);
    PURR_CHECK(heard_bumps == 1 && seen_total == 0);
    PURR_REQUIRE(purr_embed_step(e));
    BOTH_NOTING(1);
    PURR_CHECK(heard_bumps == 2 && seen_total == 7);
    PURR_REQUIRE(purr_embed_show(e, travel_of(e).last));
    PURR_CHECK(!purr_embed_step(e));
    // Its match isn't this machine's to take back
    PURR_CHECK(!purr_embed_continue(e));
    PURR_CHECK(purr_session_status_of(host).client.verified_tick + 10u >= verified(e));
    // ...but its recording is this machine's to save, from where it came in: it replays bit for bit, every tick's
    // world the one the server's machine had
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    const uint32_t recorded_to = travel_of(e).last;
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    free(copy);
    t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_REPLAY && t.first == first && t.last == recorded_to && !t.other_build);
    same = 0;
    for (uint32_t tick = first; tick <= recorded_to; tick++) {
        PURR_REQUIRE(purr_embed_show(e, tick));
        same += travel_of(e).hash == host_hashes[tick];
    }
    PURR_CHECK(same == (int)(recorded_to - first + 1u));
    t = travel_of(e);
    PURR_CHECK(t.checked == t.last && t.differs == 0 && t.unreadable == 0);
    purr_embed_replay_end(e);
    // Going on: its latest again, the same recording going on
    PURR_REQUIRE(purr_embed_pause(e, false));
    BOTH_NOTING(10);
    t = travel_of(e);
    PURR_CHECK(t.state == PURR_TRAVEL_LIVE && t.followed == 3u);
    PURR_CHECK(t.last == verified(e) && t.first == first);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    #undef BOTH_NOTING
    purr_embed_destroy(e);
    purr_session_destroy(host);
    purr_network_set(NULL);
    purr_loopback_destroy(guest_net);
}

// ---------------------------------------------------------------------------
// Several machines over loopback: the timeline recording the server's machine's session

static purr_loopback *net;
static double now;
static purr_session *machines[3];
static purr_local locals[3];
static int indices[3] = {0, 1, 2};

static void sample(void *user, const uint32_t tick, void *input)
{
    const int m = *(const int *)user;
    Move *move = input;
    move->right = (float)((tick / 7u + (uint32_t)m) % 2u);
    move->jump = tick % (11u + (uint32_t)m) == 0u;
}

static void run_for(const double seconds)
{
    for (const double until = now + seconds; now < until; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) purr_session_update(machines[i], now);
    }
}

// A Bump of `by` from machine `m`, packed as its local code's Send would be
static void bump_from(const int m, const int by)
{
    purr_local_set_session(&locals[m], PURR_SESSION_CONNECTED, purr_session_status_of(machines[m]).client.player, 0,
                           m == 0, m == 0, "");
    const Bump value = {.by = by};
    PURR_REQUIRE(purr_game_embed.command(&locals[m], (int32_t)bump_type(), 0, 0, &value, sizeof value) == PURR_COMMAND_SENT);
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&locals[m], 0, &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_session_send_command(machines[m], bytes, size));
    purr_local_command_sent(&locals[m], 0);
}

static void machines_start(purr_timeline *timeline)
{
    now = 0.0;
    net = purr_loopback_create(9);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.01, .loss = 0.05});
    for (int i = 0; i < 3; i++) {
        machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .user = &indices[i]});
        purr_local_init(&locals[i]);
    }
    const purr_session_recorder recorder = purr_timeline_recorder(timeline);
    purr_session_record(machines[0], &recorder); // From the match's start
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 3), purr_loopback_address(1), now);
}

static void machines_stop(void)
{
    for (int i = 0; i < 3; i++) {
        purr_session_destroy(machines[i]);
        purr_local_free(&locals[i]);
    }
    purr_loopback_destroy(net);
}

static const purr_world *server_world(void)
{
    return purr_session_server_world(machines[0]);
}

// Three players' inputs, joins and commands, recorded on the server's machine, replay bit for bit
PURR_TEST(timeline_replays_several_players_and_commands)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 1000});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(1.0);
    for (int i = 0; i < 6; i++) {
        bump_from(1 + i % 2, 10 + i);
        run_for(0.25);
    }
    run_for(1.0);
    PURR_REQUIRE(purr_session_status_of(machines[2]).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(server_world()->Score.total == 10 + 11 + 12 + 13 + 14 + 15);
    PURR_CHECK(purr_session_remote_players(machines[0]) == 2u);
    PURR_CHECK(purr_session_remote_players(machines[1]) == 0u);
    const uint32_t first = purr_timeline_first(timeline), last = purr_timeline_last(timeline);
    PURR_REQUIRE(purr_timeline_started(timeline) && first == 0u && last > 100u);
    PURR_CHECK(last == purr_session_status_of(machines[0]).client.verified_tick);
    PURR_CHECK(purr_game_api.hash_world(purr_timeline_world(timeline, last)) == purr_game_api.hash_world(server_world()));
    static uint64_t hashes[1024];
    for (uint32_t tick = first; tick <= last; tick++) hashes[tick] = purr_game_api.hash_world(purr_timeline_world(timeline, tick));
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    machines_stop();
    purr_timeline_destroy(timeline);

    purr_timeline_about about;
    char why[128];
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .keep = 8}, bytes, size,
                                                 &about, why, sizeof why);
    PURR_REQUIRE(replayed != NULL);
    PURR_CHECK(about.tick_rate == 30u && about.player == 1u && !about.other_build);
    PURR_CHECK(purr_timeline_first(replayed) == first && purr_timeline_last(replayed) == last);
    for (uint32_t tick = first; tick <= last; tick++) {
        const void *world = purr_timeline_world(replayed, tick);
        PURR_REQUIRE(world != NULL);
        PURR_CHECK(purr_game_api.hash_world(world) == hashes[tick]);
    }
    purr_timeline_check check;
    purr_timeline_check_of(replayed, &check);
    PURR_CHECK(check.checked == last && check.differs == 0 && check.unreadable == 0);
    // Back before the 8 it keeps: made again from the start, the same
    PURR_CHECK(purr_game_api.hash_world(purr_timeline_world(replayed, first + 5u)) == hashes[first + 5u]);
    PURR_CHECK(purr_game_api.hash_world(purr_timeline_world(replayed, first + 6u)) == hashes[first + 6u]);
    PURR_CHECK(purr_timeline_world(replayed, last + 1u) == NULL);
    purr_timeline_destroy(replayed);
    free(bytes);
}

// Players who left and came back, and one given the number of a player who left: the recording has who is who, so a
// replay says the same of each (PlayerJoined.rejoined), and going back runs their joins again
PURR_TEST(timeline_replays_who_came_back)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 1000});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(1.0);
    PURR_CHECK(server_world()->Arrivals.said == 111);
    purr_session_leave(machines[2]);
    run_for(0.5);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 4), purr_loopback_address(1), now); // As themselves
    run_for(0.5);
    PURR_CHECK(server_world()->Arrivals.said == 1112);
    const uint32_t before = purr_timeline_last(timeline);
    // Twice, a machine that forgot who it was: the match's fourth number, then the one away the longest, given away
    for (uint32_t i = 0; i < 2; i++) {
        purr_session_leave(machines[2]);
        run_for(0.5);
        purr_session_destroy(machines[2]);
        machines[2] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .user = &indices[2]});
        purr_session_join(machines[2], purr_loopback_endpoint(net, 5u + i), purr_loopback_address(1), now);
        run_for(0.5);
    }
    PURR_CHECK(server_world()->Arrivals.said == 111211);
    const uint32_t last = purr_timeline_last(timeline);
    const uint64_t hash = purr_game_api.hash_world(purr_timeline_world(timeline, last));
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    const int32_t said = server_world()->Arrivals.said;
    machines_stop();
    purr_timeline_destroy(timeline);
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .keep = 8}, bytes, size, NULL, NULL, 0);
    PURR_REQUIRE(replayed != NULL);
    const purr_world *world = purr_timeline_world(replayed, last);
    PURR_REQUIRE(world != NULL);
    PURR_CHECK(world->Arrivals.said == said && purr_game_api.hash_world(world) == hash);
    world = purr_timeline_world(replayed, before);
    PURR_REQUIRE(world != NULL);
    PURR_CHECK(world->Arrivals.said == 1112);
    purr_timeline_check check;
    purr_timeline_check_of(replayed, &check);
    PURR_CHECK(check.differs == 0 && check.unreadable == 0);
    purr_timeline_destroy(replayed);
    free(bytes);
}

// A build whose code changed (the same layout) replays to the first tick it changes: there, and on from it
static purr_game changed;
static uint8_t changed_simulation[32];
static uint32_t changed_ticks;

static void changed_tick(void *world, const purr_jobs *jobs)
{
    purr_game_api.tick(world, jobs);
    if (++changed_ticks == 50u) ((purr_world *)world)->Score.total += 1;
}

PURR_TEST(timeline_says_where_a_changed_build_differs)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(3.0);
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    const uint32_t last = purr_timeline_last(timeline);
    machines_stop();
    purr_timeline_destroy(timeline);

    changed = purr_game_api;
    changed.tick = changed_tick;
    memcpy(changed_simulation, purr_game_api.simulation, 32);
    changed_simulation[0] ^= 1u;
    changed.simulation = changed_simulation;
    changed_ticks = 0;
    purr_timeline_about about;
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &changed}, bytes, size, &about, NULL, 0);
    PURR_REQUIRE(replayed != NULL);
    PURR_CHECK(about.other_build);
    PURR_REQUIRE(purr_timeline_world(replayed, last) != NULL);
    purr_timeline_check check;
    purr_timeline_check_of(replayed, &check);
    PURR_CHECK(check.differs == 50u);
    PURR_CHECK(check.expected != check.got && check.got != 0);
    PURR_CHECK(check.checked == last);
    purr_timeline_destroy(replayed);

    changed.hash ^= 1u; // Another layout: not replayed at all
    char why[160];
    PURR_CHECK(purr_timeline_load(&(purr_timeline_desc){.game = &changed}, bytes, size, NULL, why, sizeof why) == NULL);
    PURR_CHECK(strstr(why, "a different layout") != NULL);
    PURR_CHECK(purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api}, bytes, 30, NULL, why, sizeof why) == NULL);
    free(bytes);
}

// Going back tick by tick before the ones it keeps replays a few ticks for each, not the match from its start
static uint32_t counted_ticks;

static void counted_tick(void *world, const purr_jobs *jobs)
{
    counted_ticks++;
    purr_game_api.tick(world, jobs);
}

PURR_TEST(timeline_steps_back_without_replaying_the_match)
{
    enum { KEEP = 8, TICKS_A_STEP = 8 };
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 1000});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(8.0);
    const uint32_t last = purr_timeline_last(timeline);
    static uint64_t hashes[1024];
    PURR_REQUIRE(last > 200u && last < 1000u);
    for (uint32_t tick = 0; tick <= last; tick++) hashes[tick] = purr_game_api.hash_world(purr_timeline_world(timeline, tick));
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    machines_stop();
    purr_timeline_destroy(timeline);

    purr_game counted = purr_game_api, reloaded;
    counted.tick = counted_tick;
    reloaded = counted;
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &counted, .keep = KEEP}, bytes, size,
                                                 NULL, NULL, 0);
    PURR_REQUIRE(replayed != NULL && purr_timeline_world(replayed, last) != NULL);
    counted_ticks = 0;
    for (uint32_t tick = last - KEEP + 1u; tick-- > 0;) {
        const void *world = purr_timeline_world(replayed, tick);
        PURR_REQUIRE(world != NULL);
        PURR_CHECK(purr_game_api.hash_world(world) == hashes[tick]);
    }
    PURR_CHECK(counted_ticks < last * TICKS_A_STEP);

    // Another build's from the start: none of the worlds the last one left on its way
    const uint32_t middle = last / 2u;
    PURR_REQUIRE(purr_timeline_world(replayed, middle + 1u) != NULL);
    PURR_REQUIRE(purr_timeline_world(replayed, middle) != NULL); // A step back, which leaves some
    purr_timeline_set_game(replayed, &reloaded);
    counted_ticks = 0;
    PURR_CHECK(purr_game_api.hash_world(purr_timeline_world(replayed, middle - 1u)) == hashes[middle - 1u]);
    PURR_CHECK(counted_ticks == middle - 1u);
    purr_timeline_destroy(replayed);
    free(bytes);
}

// Bytes told as the record of `tick`: how many and which say whose they are
static uint32_t made_up_record(const uint32_t tick, const uint32_t longest, uint8_t *bytes)
{
    const uint32_t size = tick % 7u ? tick * 31u % 60u : tick * 7919u % longest;
    for (uint32_t i = 0; i < size; i++) bytes[i] = (uint8_t)(tick * 13u + i);
    return size;
}

static bool records_are(const purr_timeline *t, const uint32_t first, const uint32_t last, const uint32_t longest,
                        uint8_t *bytes)
{
    if (purr_timeline_first(t) != first || purr_timeline_last(t) != last) return false;
    uint32_t size = 7;
    if (purr_timeline_record(t, first, &size) || size || purr_timeline_record(t, last + 1u, &size)) return false;
    for (uint32_t tick = first; tick < last; tick++) {
        const uint8_t *record = purr_timeline_record(t, tick + 1u, &size); // The world after it's the next tick's
        const uint32_t expected = made_up_record(tick, longest, bytes);
        if (!record || size != expected || memcmp(record, bytes, size) != 0) return false;
    }
    return true;
}

// Every record is there as it was told, whatever its size, with ticks taken back and others told in their place; past
// the most it keeps, the ones before the worlds it keeps go, and another match told from there starts with none
PURR_TEST(timeline_keeps_every_record_as_told)
{
    enum { KEEP = 300, SHORT = 9000, LONG = 3 << 20 };
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = KEEP});
    uint8_t *bytes = malloc(LONG);
    PURR_REQUIRE(timeline != NULL && bytes != NULL);
    static purr_world world;
    purr_world_init(&world, 1.0f / 30.0f);
    const uint32_t start = 5;
    purr_timeline_begin(timeline, &world, start);
    uint32_t tick = start;
    for (; tick < 3000u; tick++) purr_timeline_tick(timeline, tick, bytes, made_up_record(tick, SHORT, bytes), &world);
    PURR_CHECK(records_are(timeline, start, 3000u, SHORT, bytes));

    // Each of these is among the worlds kept, so nothing is replayed
    const uint32_t backs[] = {2990u, 2816u, 2817u, 2700u, 2700u, 2561u};
    for (uint32_t i = 0; i < sizeof backs / sizeof backs[0]; i++) {
        PURR_REQUIRE(purr_timeline_cut(timeline, backs[i], &world));
        PURR_CHECK(records_are(timeline, start, backs[i], SHORT, bytes));
        for (tick = backs[i]; tick < backs[i] + 10u * i; tick++) {
            purr_timeline_tick(timeline, tick, bytes, made_up_record(tick, SHORT, bytes), &world);
        }
        PURR_CHECK(records_are(timeline, start, tick, SHORT, bytes));
    }

    // Long ones, until the first go
    purr_timeline_begin(timeline, &world, start);
    PURR_CHECK(records_are(timeline, start, start, LONG, bytes));
    for (tick = start; purr_timeline_first(timeline) == start && tick < 2000u; tick++) {
        purr_timeline_tick(timeline, tick, bytes, made_up_record(tick, LONG, bytes), &world);
    }
    const uint32_t from = tick + 1u - KEEP;
    PURR_CHECK(tick > start + KEEP && tick < 2000u);
    PURR_CHECK(records_are(timeline, from, tick, LONG, bytes));
    PURR_REQUIRE(purr_timeline_cut(timeline, from, &world)); // ...and back to the very first left
    PURR_CHECK(records_are(timeline, from, from, LONG, bytes));
    purr_timeline_tick(timeline, from, bytes, made_up_record(from, LONG, bytes), &world);
    PURR_CHECK(records_are(timeline, from, from + 1u, LONG, bytes));

    purr_timeline_begin(timeline, &world, 40u);
    for (tick = 40u; tick < 600u; tick++) purr_timeline_tick(timeline, tick, bytes, made_up_record(tick, SHORT, bytes), &world);
    PURR_CHECK(records_are(timeline, 40u, 600u, SHORT, bytes));
    purr_timeline_destroy(timeline);
    purr_world_free(&world);
    free(bytes);
}

// The server's machine goes back with two other machines in its match: they're sent its world again and play on
// in it with no command lost or twice, and the recording replays bit for bit
PURR_TEST(timeline_rewinds_with_other_machines_in_the_match)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 1000});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(1.5);
    const uint32_t back = purr_timeline_last(timeline);
    bump_from(1, 100);
    run_for(1.0);
    PURR_REQUIRE(server_world()->Score.total == 100);
    bump_from(2, 7); // On its way as the match goes back: it goes in, once
    const void *then = purr_timeline_world(timeline, back);
    PURR_REQUIRE(then != NULL);
    PURR_REQUIRE(purr_session_rewind(machines[0], then));
    PURR_REQUIRE(purr_timeline_cut(timeline, back, server_world()));
    PURR_CHECK(purr_timeline_last(timeline) == back);
    PURR_CHECK(server_world()->Score.total == 0); // The 100 went with the ticks after it
    run_for(2.0);
    bump_from(1, 1);
    run_for(1.0);
    PURR_CHECK(server_world()->Score.total == 8);
    for (int i = 0; i < 3; i++) {
        const purr_client_status s = purr_session_status_of(machines[i]).client;
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.verified_tick + 15u >= purr_session_status_of(machines[0]).client.verified_tick);
    }
    // Every machine's verified world is the server's at that tick: they went back too
    run_for(0.5);
    const uint32_t last = purr_timeline_last(timeline);
    PURR_CHECK(purr_timeline_last(timeline) > back + 60u);
    static uint64_t hashes[2048];
    for (uint32_t tick = 0; tick <= last; tick++) hashes[tick] = purr_game_api.hash_world(purr_timeline_world(timeline, tick));
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    if (getenv("PURR_TRAVEL_RECORDING")) { // One that doesn't say its layout, for travel_layout.c's build to refuse
        char plain[1100];
        snprintf(plain, sizeof plain, "%s.plain", getenv("PURR_TRAVEL_RECORDING"));
        FILE *f = fopen(plain, "wb");
        PURR_REQUIRE(f != NULL);
        PURR_CHECK(fwrite(bytes, 1, size, f) == size);
        fclose(f);
    }
    machines_stop();
    purr_timeline_destroy(timeline);
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api, .keep = 4}, bytes, size,
                                                 NULL, NULL, 0);
    PURR_REQUIRE(replayed != NULL);
    for (uint32_t tick = 0; tick <= last; tick++) {
        const void *world = purr_timeline_world(replayed, tick);
        PURR_REQUIRE(world != NULL);
        PURR_CHECK(purr_game_api.hash_world(world) == hashes[tick]);
    }
    purr_timeline_check check;
    purr_timeline_check_of(replayed, &check);
    PURR_CHECK(check.differs == 0 && check.unreadable == 0);
    purr_timeline_destroy(replayed);
    free(bytes);
}

// Going on from a tick whose world was edited, twice with nothing between: the recording still has the edit
PURR_TEST(timeline_keeps_an_edit_the_match_goes_on_from_twice)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 1000});
    PURR_REQUIRE(timeline != NULL);
    machines_start(timeline);
    run_for(1.5);
    machines_stop();
    const uint32_t back = purr_timeline_last(timeline) / 2u;
    static purr_world edited;
    purr_game_api.copy_world(&edited, purr_timeline_world(timeline, back));
    edited.Score.total += 5;
    for (int i = 0; i < 2; i++) PURR_REQUIRE(purr_timeline_cut(timeline, back, &edited));
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(timeline, 30, 1, &size);
    PURR_REQUIRE(bytes != NULL);
    purr_timeline_destroy(timeline);
    purr_timeline *replayed = purr_timeline_load(&(purr_timeline_desc){.game = &purr_game_api}, bytes, size, NULL, NULL, 0);
    PURR_REQUIRE(replayed != NULL);
    const void *world = purr_timeline_world(replayed, back);
    PURR_REQUIRE(world != NULL);
    PURR_CHECK(purr_game_api.hash_world(world) == purr_game_api.hash_world(&edited));
    purr_timeline_destroy(replayed);
    free(bytes);
}

// A recorder that takes no records follows a match another machine runs (as every recorder does in a game that hides
// state): the latest ticks its client had confirmed, each the server's world, with what each sent; nothing before
// them, nothing to save or to go back to
PURR_TEST(timeline_follows_a_client_that_keeps_no_records)
{
    purr_timeline *timeline = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 2048});
    purr_timeline *followed = purr_timeline_create(&(purr_timeline_desc){.game = &purr_game_api, .keep = 20});
    PURR_REQUIRE(timeline != NULL && followed != NULL);
    machines_start(timeline);
    purr_session_recorder only = purr_timeline_recorder(followed);
    only.begin = NULL;
    only.tick = NULL;
    purr_session_record(machines[1], &only);
    purr_session_events(machines[1]); // Its host takes what's heard, so its ticks record it
    run_for(2.0);
    bump_from(2, 9);
    run_for(0.4);
    PURR_CHECK(purr_timeline_follows(followed));
    const uint32_t first = purr_timeline_first(followed), last = purr_timeline_last(followed);
    PURR_CHECK(last == purr_session_status_of(machines[1]).client.verified_tick);
    PURR_CHECK(last > first && last - first <= 19u);
    uint32_t same = 0, heard = 0;
    for (uint32_t tick = first; tick <= last; tick++) {
        const void *kept = purr_timeline_world(followed, tick);
        PURR_REQUIRE(kept != NULL);
        const uint64_t hash = purr_game_api.hash_world(kept);
        const void *servers = purr_timeline_world(timeline, tick);
        same += servers && purr_game_api.hash_world(servers) == hash;
        purr_event_log log = {0};
        purr_timeline_heard(followed, tick, &log);
        heard += log.count;
        purr_event_log_free(&log);
    }
    PURR_CHECK(same == last - first + 1u);
    PURR_CHECK(heard == 1u); // The Bump's Bumped, at the tick that sent it
    PURR_CHECK(first == 0u || purr_timeline_world(followed, first - 1u) == NULL);
    uint32_t size = 7;
    PURR_CHECK(purr_timeline_save(followed, 30, 2, &size) == NULL && size == 0);
    PURR_CHECK(!purr_timeline_cut(followed, last, purr_timeline_world(followed, last)));
    machines_stop();
    purr_timeline_destroy(timeline);
    purr_timeline_destroy(followed);
}

PURR_TEST(embed_checkpoint_restarts_the_host_and_guests_rejoin)
{
    guest_net = purr_loopback_create(3);
    guest_now = 0.0;
    purr_network_set(&guest_network);
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample_none});
    both(e, guest, 20);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0));
    both(e, guest, 2);
    purr_session_join(guest, purr_loopback_endpoint(guest_net, 2), purr_loopback_address(1), guest_now);
    both(e, guest, 60);
    PURR_REQUIRE(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED);
    const Bump bump = {.by = 7};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &bump, sizeof bump));
    both(e, guest, 10);
    purr_embed_checkpoint out;
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &out);
    PURR_REQUIRE(saved && size && verified(e) > 10);
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &bump, sizeof bump));
    both(e, guest, 10);
    PURR_CHECK(seen_total == 14);
    PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, saved, size, &out));
    PURR_CHECK(strstr(out.said, "New session ticks start at 0") && strstr(out.said, "Open the match again"));
    PURR_CHECK(out.reopen && !out.converted && out.lost[0] == '\0' && out.tick > 10); // The same, for a program's own words
    both(e, guest, 4);
    purr_embed_status host;
    purr_embed_status_of(e, &host);
    PURR_CHECK(host.server && !host.open && host.verified_tick <= 4 && seen_total == 7);
    purr_embed_travel_keep(e, 100.0f);
    const purr_client_status left = purr_session_status_of(guest).client;
    PURR_CHECK(left.state == PURR_SESSION_OFFLINE && left.reason == PURR_DISCONNECT_SERVER_LEFT);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0));
    both(e, guest, 2);
    purr_session_join(guest, purr_loopback_endpoint(guest_net, 2), purr_loopback_address(1), guest_now);
    both(e, guest, 60);
    PURR_CHECK(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(guest_verified(guest) && guest_verified(guest)->Score.total == 7);
    PURR_CHECK(travel_of(e).last == verified(e)); // The restored game clock began well past session tick zero
    purr_embed_destroy(e);
    purr_session_destroy(guest);
    purr_network_set(NULL);
    purr_loopback_destroy(guest_net);
}

// Hosts own their byte copies, which may be unaligned and outlive later saves. A refused load must leave
// the current match running. Repeatedly rewind and replay a command, checking the views and handler too.
PURR_TEST(embed_checkpoint_bytes_rewind_without_leaking_later_commands)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 40, NULL);
    purr_embed_checkpoint out;
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_checkpoint_save_bytes(e, &size, &out);
    PURR_REQUIRE(saved && size > 1);
    uint8_t *copy = malloc((size_t)size + 1u);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy + 1, saved, size);
    const int steps = seen_steps;
    purr_embed_desync_check(e, true);
    for (int i = 1; i <= 64; ++i) {
        const Bump bump = {.by = i};
        heard_bumps = 0;
        PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &bump, sizeof bump));
        frames(e, 8, NULL);
        PURR_CHECK(seen_total == i && heard_bumps == 1 && heard_by == i);
        uint32_t later_size = 0;
        PURR_REQUIRE(purr_embed_checkpoint_save_bytes(e, &later_size, &out) && later_size);
        PURR_CHECK(!purr_embed_checkpoint_load_bytes(e, copy + 1, size - 1u, &out));
        PURR_CHECK(out.said[0] != '\0');
        frames(e, 2, NULL);
        PURR_CHECK(seen_total == i);
        PURR_REQUIRE(purr_embed_checkpoint_load_bytes(e, copy + 1, size, &out));
        frames(e, 2, NULL);
        PURR_CHECK(seen_steps >= steps && seen_steps <= steps + 2 && seen_total == 0);
        PURR_CHECK(heard_bumps == 1);
    }
    purr_embed_desync_check(e, false);
    free(copy);
    purr_embed_destroy(e);
}

// A match saved and the game started again from it (purr_embed_checkpoint_save, purr_embed_checkpoint_go): what
// another program's own stop and start goes on with (Unity's Play ended and entered again). The
// second game is another embed, as another run of the program has one.
PURR_TEST(embed_saves_a_match_and_a_later_game_goes_on_from_it)
{
    const char *recording = getenv("PURR_TRAVEL_RECORDING");
    char folder[2048];
    snprintf(folder, sizeof folder, "%s.checkpoints", recording && recording[0] ? recording : "travel");
    purr_embed_checkpoint out;
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_input walking = {0};
    hold(&walking, KEY_D, true);
    frames(e, 80, &walking); // 40 ticks walked
    const Bump value = {.by = 7};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &value, sizeof value));
    frames(e, 4, &walking);
    PURR_CHECK(seen_steps >= 38 && seen_total == 7 && seen_x > 1.0f);
    const bool saved = purr_embed_checkpoint_save(e, folder, "play", &out);
#ifdef __wasm__
    // A page keeps no files of its own: said, and nothing else comes of it
    PURR_CHECK(!saved && strstr(out.said, "a web page can't write files") != NULL);
    PURR_CHECK(!purr_embed_checkpoint_go(e, folder, "play", &out) && strstr(out.said, "a web page can't read files") != NULL);
    frames(e, 2, &walking);
    PURR_CHECK(seen_steps >= 39);
    purr_embed_destroy(e);
#else
    PURR_REQUIRE(saved);
    PURR_CHECK(strncmp(out.said, "Saved play, at tick ", 20) == 0);
    const uint32_t saved_tick = out.tick;
    PURR_CHECK(saved_tick > 0);
    const int steps = seen_steps;
    const float x = seen_x;
    // The match plays on after it was saved: what is gone on with later is what was saved, not what came after
    frames(e, 60, &walking);
    PURR_CHECK(seen_steps >= steps + 28);
    // A name no checkpoint is saved under, and a name that can't be one: refused in words, the match as it is
    const int before = seen_steps;
    PURR_CHECK(!purr_embed_checkpoint_go(e, folder, "another", &out) && out.said[0] != '\0' && out.tick == 0);
    PURR_CHECK(!purr_embed_checkpoint_save(e, folder, "no/name", &out) && strncmp(out.said, "no/name isn't saved: ", 21) == 0);
    frames(e, 2, &walking);
    PURR_CHECK(seen_steps >= before && seen_steps <= before + 2);
    purr_embed_destroy(e);

    // Another run: the game from its start, which then goes on from the saved match. Its walker is the one this
    // machine's player had (no second one joins), where it had walked to, and the score is what the command made it.
    e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 4, NULL);
    PURR_CHECK(seen_steps >= 0 && seen_steps <= 3 && seen_total == 0);
    purr_embed_travel_keep(e, 2.0f);
    frames(e, 4, NULL);
    PURR_REQUIRE(purr_embed_checkpoint_go(e, folder, "play", &out));
    PURR_CHECK(strncmp(out.said, "Loaded play, from tick ", 23) == 0);
    PURR_CHECK(out.tick == saved_tick && !out.reopen && !out.converted);
    frames(e, 2, NULL);
    PURR_CHECK(seen_steps >= steps && seen_steps <= steps + 2);
    PURR_CHECK(seen_total == 7);
    // Nobody walks: it stands where the saved world had it, which is where it was drawn as the match was saved or
    // up to a tick's walk further (a view draws between the last two ticks; a tick walks a thirtieth)
    const float stood = seen_x;
    PURR_CHECK(stood >= x && stood < x + 0.05f);
    frames(e, 6, NULL);
    PURR_CHECK(seen_x == stood);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.server);
    // ...and it plays on: this machine's input moves the same walker, and a command counts on
    frames(e, 60, &walking);
    PURR_CHECK(seen_steps >= steps + 28 && seen_x > stood + 0.5f);
    const Bump more = {.by = 2};
    PURR_REQUIRE(purr_embed_command(e, bump_type(), 0, 0, &more, sizeof more));
    frames(e, 4, &walking);
    PURR_CHECK(seen_total == 9);
    // What time travel keeps is the match that goes on: its ticks, kept from where it was gone on with
    const purr_embed_travel kept = travel_of(e);
    PURR_CHECK(kept.last > kept.first);
    // Gone on with twice: the second time from the same saved match, not from where the first had got to
    PURR_REQUIRE(purr_embed_checkpoint_go(e, folder, "play", &out));
    frames(e, 2, NULL);
    PURR_CHECK(seen_steps >= steps && seen_steps <= steps + 2 && seen_total == 7);
    PURR_CHECK(seen_x == stood); // To the bit
    purr_embed_destroy(e);
#endif
}
