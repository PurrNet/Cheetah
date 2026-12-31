// Purr inside another program's frame (purr/embed.h), as that program runs
// it: platform/tests/embed.purr, its frames' lengths and input made up here.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/hosting.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/time.h"
#include "purr_test.h"
#include "embedded.h"

// What the game's view saw at the last frame (embed.purr's Show).
static int seen_ticks = -1, seen_presses = -1;

void Seen(const int ticks, const int presses)
{
    seen_ticks = ticks;
    seen_presses = presses;
}

// What the game's view read of the counter's local fields at the last frame (embed.purr's Holding): how long its
// `note` is, a local field with a declared default, its `number`, and the other program's objects it holds, each the
// number that program gave it, 0 where it gave none.
static int held_note = -1, held_number = -1;
static purr_external_ref held_shape, held_look, held_ding;

void Held(const int note, const int number, const purr_external_ref shape, const purr_external_ref look,
          const purr_external_ref ding)
{
    held_note = note;
    held_number = number;
    held_shape = shape;
    held_look = look;
    held_ding = ding;
}

static char program[] = "embed";

static purr_embed *start(int argc, char **argv)
{
    seen_ticks = seen_presses = held_note = held_number = -1;
    held_shape = held_look = held_ding = (purr_external_ref){0};
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = argc, .argv = argv});
}

// `count` frames of a 60th of a second, with `input` in each.
static void frames(purr_embed *e, const int count, const purr_embed_input *input)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, 1.0f / 60.0f, input, 800.0f, 600.0f);
}

static void hold_key(purr_embed_input *input, const unsigned key, const bool held)
{
    if (held) input->keys[key / 8] |= (uint8_t)(1u << key % 8);
    else input->keys[key / 8] &= (uint8_t)~(1u << key % 8);
}

// Main's match starts on this machine, and ticks at its rate by the frames' lengths: a second of them is 30 ticks.
PURR_TEST(embed_runs_main)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    PURR_CHECK(start(2, argv) == NULL); // One at a time
    PURR_CHECK(purr_embed_abi() == PURR_EMBED_ABI);
    frames(e, 60, NULL);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.server);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(!status.open);
    PURR_CHECK(status.room[0] == '\0'); // A closed match is in no room
    PURR_CHECK(seen_ticks >= 27 && seen_ticks <= 30);
    purr_embed_destroy(e);
}

// The other program's tick rate goes over the game's: --tick-rate from the start, and purr_embed_tick_rate for the
// next match, the one that runs keeping its own. One that's no rate is left out with a line, and the game's stands.
PURR_TEST(embed_ticks_at_the_rate_it_is_given)
{
    char *argv[] = {program, (char *)"--tick-rate", (char *)"20", (char *)"--start"};
    purr_embed *e = start(4, argv);
    PURR_REQUIRE(e);
    frames(e, 60, NULL);
    PURR_CHECK(seen_ticks >= 17 && seen_ticks <= 20);
    purr_embed_tick_rate(e, 60u);
    const int before = seen_ticks;
    frames(e, 60, NULL);
    PURR_CHECK(seen_ticks - before >= 17 && seen_ticks - before <= 21); // The same match, at its own rate
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0));
    frames(e, 60, NULL);
    PURR_CHECK(seen_ticks >= 54 && seen_ticks <= 60);
    purr_embed_destroy(e);

    char *wrong[] = {program, (char *)"--tick-rate", (char *)"0"};
    e = start(3, wrong);
    PURR_REQUIRE(e);
    purr_embed_destroy(e);
}

#if !defined(__wasm__)
// Admission to the dedicated server succeeds before the match itself can refuse the player.
PURR_TEST(embed_dedicated_room_after_refusal)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e);
    purr_transport udp;
    uint16_t port = 47500;
    while (port < 47600 && !purr_platform_udp_open_local(port, &udp)) port++;
    PURR_REQUIRE(port < 47600);
    purr_hosting *host = purr_hosting_create(&(purr_hosting_desc){
        .game = &purr_game_api, .transport = udp, .entropy = purr_platform_entropy,
        .max_matches = 2, .max_connections = 4, .allow_anonymous_join = true}, 0);
    PURR_REQUIRE(host);
    double now = 0;
    purr_embed_status status;
    for (int attempt = 0; attempt < 2; attempt++) {
        const uint64_t match = purr_hosting_start(host, &(purr_server_desc){0});
        PURR_REQUIRE(match);
        if (!attempt) { // Reserve every seat so the match refuses the guest as full.
            purr_server *server = purr_hosting_server(host, match);
            for (uint32_t i = 0; i < purr_game_players(&purr_game_api); i++)
                PURR_REQUIRE(purr_server_admit(server, purr_player_from_index(i), i + 1u));
        }
        char address[64];
        snprintf(address, sizeof address, "127.0.0.1/%llu", (unsigned long long)match);
        PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_CONNECT, address, port));
        // UDP delivery runs on the OS clock. Don't simulate a connection timeout
        // in a few milliseconds while the loopback packets are still queued.
        uint64_t last = purr_time_now_ns();
        for (int frame = 0; frame < 600; frame++) {
            frames(e, 1, NULL);
            now += 1.0 / 60.0;
            purr_hosting_update(host, now);
            purr_embed_status_of(e, &status);
            if (attempt ? status.state == PURR_SESSION_CONNECTED : status.reason == PURR_DISCONNECT_FULL) break;
            while (purr_time_now_ns() - last < 1000000000ull / 60) purr_yield();
            last = purr_time_now_ns();
        }
        if (!attempt) {
            PURR_CHECK(status.state == PURR_SESSION_OFFLINE && status.reason == PURR_DISCONNECT_FULL);
            PURR_CHECK(status.room[0] == '\0');
        } else {
            PURR_CHECK(status.state == PURR_SESSION_CONNECTED && strcmp(status.room, address) == 0);
            PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
            purr_embed_status_of(e, &status);
            PURR_CHECK(status.state == PURR_SESSION_OFFLINE && status.room[0] == '\0');
        }
    }
    purr_hosting_destroy(host);
    purr_embed_destroy(e);
}
#endif

// A row of purr_embed_profile_window's block, as the header lays it out
typedef struct profile_row {
    double ms, share;
    uint32_t line, column;
    char name[64], file[256], words[5][16]; // Milliseconds, percent, a run, the last run, runs
} profile_row;

typedef struct profile_read {
    uint32_t version, number, state, ticks, ticks_again, rollbacks, frames;
    double seconds, systems_ms, after_ms, again_ms, rollback_ms;
    uint32_t bars, systems, views;
    char summary[256], rolled[256];
    profile_row rows[64];
} profile_read;

static void profile_bytes(const uint8_t *p, uint32_t *at, void *out, const uint32_t n)
{
    memcpy(out, p + *at, n);
    *at += n;
}

static void profile_string(const uint8_t *p, uint32_t *at, char *out, const uint32_t room)
{
    uint16_t n;
    profile_bytes(p, at, &n, sizeof n);
    const uint32_t kept = n < room - 1u ? n : room - 1u;
    memcpy(out, p + *at, kept);
    out[kept] = '\0';
    *at += n;
}

static profile_read profile_of(purr_embed *e, const float seconds)
{
    profile_read r;
    memset(&r, 0, sizeof r);
    uint32_t size = 0, at = 0;
    const uint8_t *p = purr_embed_profile_window(e, seconds, &size);
    PURR_CHECK((p != NULL) == (size != 0u));
    if (!p) return r;
    char skipped[256];
    profile_bytes(p, &at, &r.version, 28);
    PURR_CHECK(r.version == 1u);
    profile_bytes(p, &at, &r.seconds, 40);
    profile_string(p, &at, r.summary, sizeof r.summary);
    profile_string(p, &at, r.rolled, sizeof r.rolled);
    profile_string(p, &at, skipped, sizeof skipped);
    profile_bytes(p, &at, &r.bars, 4);
    at += r.bars * 8u;
    for (uint32_t table = 0; table < 2u; table++) {
        uint32_t *count = table ? &r.views : &r.systems;
        profile_bytes(p, &at, count, 4);
        PURR_CHECK(r.systems + r.views <= 64u);
        for (uint32_t i = 0; i < *count; i++) {
            profile_row *row = &r.rows[(table ? r.systems : 0u) + i];
            profile_bytes(p, &at, &row->ms, 8);
            profile_bytes(p, &at, &row->share, 8);
            profile_bytes(p, &at, &row->line, 4);
            profile_bytes(p, &at, &row->column, 4);
            profile_string(p, &at, row->name, sizeof row->name);
            profile_string(p, &at, row->file, sizeof row->file);
            for (uint32_t n = 0; n < 5u; n++) profile_string(p, &at, row->words[n], sizeof row->words[n]);
        }
    }
    PURR_CHECK(at == size); // Nothing after the views
    return r;
}

static const profile_row *profile_row_named(const profile_read *r, const char *name, const bool view)
{
    const uint32_t from = view ? r->systems : 0u, to = view ? r->systems + r->views : r->systems;
    for (uint32_t i = from; i < to; i++) {
        if (strcmp(r->rows[i].name, name) == 0) return &r->rows[i];
    }
    return NULL;
}

// Where the match's time goes, for the other program's window: nothing measured until it's turned on, then each
// system once a tick and each view once a frame, by its name and its place in the game's code; turned off, what was
// measured stays as it was.
PURR_TEST(embed_profile_measures_systems_and_views)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    uint32_t size = 1;
    PURR_CHECK(purr_embed_profile_window(NULL, 1.0f, &size) == NULL && size == 0u);
    purr_embed_profile_totals totals = {.ticks = 1};
    purr_embed_profile_of(NULL, &totals);
    PURR_CHECK(totals.ticks == 0u);
    frames(e, 60, NULL);
    PURR_CHECK(purr_embed_profile_window(e, 0.0f, &size) == NULL && size == 0u); // Nothing is measured unasked
    purr_embed_profile_of(e, &totals);
    PURR_CHECK(totals.ticks == 0u && totals.systems_ms == 0.0);

    purr_embed_profile(e, true);
    frames(e, 61, NULL);
    purr_embed_profile_of(e, &totals);
    PURR_CHECK(totals.ticks >= 28u && totals.ticks <= 32u && totals.systems_ms > 0.0); // 30 ticks a second
    PURR_CHECK(totals.ticks_again <= totals.ticks && totals.again_ms <= totals.systems_ms + totals.after_ms);
    PURR_CHECK(totals.rollbacks <= totals.ticks_again && totals.rollback_ms >= totals.again_ms);
    const profile_read on = profile_of(e, 1.0f);
    PURR_CHECK(on.ticks >= 28u && on.ticks <= 31u && on.frames >= 59u && on.frames <= 61u && on.state == 0u);
    PURR_CHECK(on.seconds > 0.98 && on.seconds < 1.02 && on.bars >= 3u);
    PURR_CHECK(on.systems >= 3u && on.views >= 3u && on.systems_ms > 0.0);
    PURR_CHECK(strstr(on.summary, " ticks a second, ") != NULL);
    PURR_CHECK(on.rollbacks == 0u && strcmp(on.rolled, "Rollbacks: none") == 0); // This machine hosts: it guesses nothing
    const profile_row *count = profile_row_named(&on, "Count", false);
    PURR_CHECK(count != NULL && strcmp(count->words[4], "1.00") == 0); // Once a tick
    PURR_CHECK(strstr(count->file, "embed.purr") != NULL && count->line == 162u && count->column > 0u);
    const profile_row *show = profile_row_named(&on, "Show", true);
    PURR_CHECK(show != NULL && strcmp(show->words[4], "1.00") == 0); // Once a frame
    PURR_CHECK(strstr(show->file, "embed.purr") != NULL && show->line == 190u);

    // Off, what was measured stays, however long the match goes on
    purr_embed_profile(e, false);
    frames(e, 60, NULL);
    const profile_read later = profile_of(e, 1.0f);
    PURR_CHECK(later.state == 2u && later.ticks == on.ticks && later.seconds == on.seconds);
    purr_embed_profile_totals still;
    purr_embed_profile_of(e, &still);
    PURR_CHECK(still.ticks == totals.ticks && still.systems_ms == totals.systems_ms);
    purr_embed_profile(e, true);
    frames(e, 60, NULL);
    const profile_read again = profile_of(e, 1.0f);
    PURR_CHECK(again.number != on.number && again.ticks >= 28u && again.ticks <= 32u); // The time in between isn't the match's
    purr_embed_profile_clear(e);
    PURR_CHECK(purr_embed_profile_window(e, 0.0f, &size) == NULL);
    seen_ticks = -1;
    purr_embed_destroy(e);

    // The next game's starts from nothing
    e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 60, NULL);
    purr_embed_profile_of(e, &totals);
    PURR_CHECK(totals.ticks == 0u && purr_embed_profile_window(e, 0.0f, &size) == NULL);
    purr_embed_destroy(e);
}

// The host says which purr built it to whoever asks, as it was told as it was loaded (purr_embed_made_by): what a
// program that loads a game's library itself sets beside that library's own text
PURR_TEST(embed_says_which_purr_built_it)
{
    PURR_CHECK(purr_embed_built_by() == NULL); // Never said: a host linked with its game, as this test is
    static const char said[] = "0.0.1 (0123456789abcdef)";
    purr_embed_made_by(said);
    PURR_CHECK(purr_embed_built_by() == said); // The text itself, where it is
    purr_embed_made_by(NULL);
    PURR_CHECK(purr_embed_built_by() == NULL);
}

// A key held for one frame between two ticks reaches the next tick's input once, as from a window.
PURR_TEST(embed_input_reaches_ticks)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    purr_embed_input input = {0};
    frames(e, 10, &input);
    hold_key(&input, 36, true); // space: after the 26 letters and 10 digits, in purr_keyboard's order
    frames(e, 1, &input);
    hold_key(&input, 36, false);
    frames(e, 10, &input);
    PURR_CHECK(seen_presses == 1);
    purr_embed_destroy(e);
}

// Requests go as local code's do: out of the match and into Main's again; a scene that's none isn't taken.
PURR_TEST(embed_requests)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 5, NULL);
    PURR_CHECK(!purr_embed_request(e, PURR_REQUEST_START, "Nowhere", 0));
    PURR_CHECK(!purr_embed_request(e, PURR_REQUEST_JOIN, "", 0));
    PURR_CHECK(!purr_embed_request(e, PURR_REQUEST_COPY, "text", 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    frames(e, 2, NULL);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_OFFLINE);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0));
    seen_ticks = -1;
    frames(e, 30, NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(seen_ticks >= 12 && seen_ticks <= 15); // A new match, counted from its start
    purr_embed_destroy(e);
}

// A flag that's wrong is left out, and the program goes on, where the standard host would end it.
PURR_TEST(embed_bad_flags_left_out)
{
    char seed[] = "--seed", bad[] = "lots", dir[] = "--data-dir", dash[] = "-x";
    char *argv[] = {program, seed, bad, dir, dash, (char *)"--start"};
    purr_embed *e = start(6, argv);
    PURR_CHECK(e != NULL);
    frames(e, 30, NULL);
    PURR_CHECK(seen_ticks >= 12);
    purr_embed_destroy(e);
}

// Frames whose lengths make no time (NaN, below 0) add none, whatever screen they say.
PURR_TEST(embed_bad_frames)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 30, NULL);
    const int ticks = seen_ticks;
    float nan_value;
    const uint32_t nan_bits = 0x7fc00000u;
    memcpy(&nan_value, &nan_bits, sizeof nan_value);
    purr_embed_frame(e, nan_value, NULL, nan_value, -5.0f);
    purr_embed_frame(e, -1.0f, NULL, nan_value, -5.0f);
    PURR_CHECK(seen_ticks == ticks);
    purr_embed_destroy(e);
}

// The layout's type named `name`, or -1.
static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

// The packet's section of `kind` for `type`: its count, its rows (or NULL) and values, as another language finds them.
static const uint8_t *section(const uint8_t *p, const uint32_t size, const uint32_t kind, const int32_t type, uint32_t *count,
                              const uint8_t **rows)
{
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return NULL;
        const uint32_t k = u32_at(p, at), t = u32_at(p, at + 4), n = u32_at(p, at + 8), bytes = u32_at(p, at + 16);
        const uint8_t *data = p + at + PURR_PACKET_SECTION;
        if (k == kind && (int32_t)t == type) {
            *count = n;
            const bool has_rows = kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL;
            if (rows) *rows = has_rows ? data : NULL;
            return has_rows ? data + ((n * 4u + 7u) & ~7u) : data;
        }
        at += PURR_PACKET_SECTION + bytes;
    }
    return NULL;
}

// The text or list a packet's handle names, in its STRINGS.
static const uint8_t *strings_entry(const uint8_t *p, const uint32_t size, const purr_handle handle, uint32_t *length)
{
    uint32_t count = 0;
    const uint8_t *entries = section(p, size, PURR_PACKET_STRINGS, 0, &count, NULL);
    if (!entries || handle == 0 || handle > count) return NULL;
    *length = u32_at(entries, (handle - 1u) * 8u + 4u);
    return entries + count * 8u + u32_at(entries, (handle - 1u) * 8u);
}

// The frame's view packet holds the entity, its components blended as views see them, text and lists, and singletons.
PURR_TEST(embed_view_packet)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 30, NULL);
    uint32_t size = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_CHECK(p != NULL && size >= PURR_PACKET_HEADER);
    PURR_CHECK(u32_at(p, 0) == PURR_PACKET_MAGIC && u32_at(p, 4) == PURR_PACKET_VERSION && u32_at(p, 16) == size);
    uint64_t hash;
    memcpy(&hash, p + 8, sizeof hash);
    PURR_CHECK(hash == purr_game_api.hash);
    PURR_CHECK(u32_at(p, 20) == 1u); // In a match
    PURR_CHECK(u32_at(p, 36) == 2u); // Two entities: Main's scene, and this machine's player's counter
    uint32_t count = 0;
    const uint8_t *rows = NULL;
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows);
    PURR_CHECK(values != NULL && count == 1u && u32_at(rows, 0) < 2u);
    const uint32_t entity = PURR_PACKET_HEADER + u32_at(rows, 0) * PURR_PACKET_ENTITY;
    PURR_CHECK(u32_at(p, entity + 16) == 3u); // Owned, and by this machine's player
    PURR_CHECK(u32_at(p, entity + 24) == PURR_PACKET_NONE); // A root
    PURR_CHECK(u32_at(p, entity + 28) == 0u); // Nothing's there
    uint8_t key[16]; // Which entity it is: the same frame after frame
    memcpy(key, p + entity, sizeof key);
    Counter counter;
    memcpy(&counter, values, sizeof counter);
    PURR_CHECK(counter.ticks == seen_ticks);
    uint32_t length = 0;
    const uint8_t *label = strings_entry(p, size, counter.label.at, &length);
    PURR_CHECK(label && length == 7u && memcmp(label, "counted", 7) == 0);
    const uint8_t *marks = strings_entry(p, size, counter.marks.at, &length);
    int32_t mark[3];
    PURR_CHECK(marks && length == sizeof mark);
    memcpy(mark, marks, sizeof mark);
    PURR_CHECK(mark[0] == 4 && mark[1] == 5 && mark[2] == 6);
    const uint8_t *tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_CHECK(tally != NULL && count == 1u);
    float level;
    memcpy(&level, tally + offsetof(Tally, level), sizeof level);
    PURR_CHECK(level > 0.3f && level < 0.6f); // About half a second of ticks, blended between the last two
    frames(e, 5, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 2u);
    values = section(p, size, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    PURR_CHECK(memcmp(p + PURR_PACKET_HEADER + u32_at(rows, 0) * PURR_PACKET_ENTITY, key, sizeof key) == 0);
    purr_embed_destroy(e);
}

// How many events of `type` the packet's EVENTS has
static uint32_t heard_of(const uint8_t *p, const uint32_t size, const uint32_t type)
{
    uint32_t count = 0, found = 0, at = 0;
    const uint8_t *records = section(p, size, PURR_PACKET_EVENTS, 0, &count, NULL);
    for (uint32_t i = 0; records && i < count; i++) {
        found += u32_at(records, at + 4) == type;
        at += u32_at(records, at);
    }
    return found;
}

static void want(uint64_t *bits, const int32_t type)
{
    bits[type >> 6] |= 1ull << (type & 63);
}

static float tally_level(const uint8_t *p, uint32_t size);

// The packet carries what the other program reads (purr_embed_view_want): a component, a singleton or an event
// nothing reads is left out, the entities and what's read are as they were, and a type asked for between two frames
// is in the same frame's packet written again (purr_embed_view_again), with the events it had, or in a packet beside it
// (purr_embed_view_more).
PURR_TEST(embed_view_carries_what_is_read)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 30, NULL);
    const int32_t counter = type_named("Counter"), tally = type_named("Tally"), shelf = type_named("Shelf");
    const uint32_t ticked = purr_game_layout.type_count + 2u; // After the commands, Bump and Rename
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(counter >= 0 && tally >= 0 && shelf >= 0 && types <= 256u);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    const uint32_t whole = size;
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, counter, &count, NULL) != NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, shelf, &count, NULL) != NULL);

    // The counter alone: no singleton, and none of Shelf's lists, maps and grid in STRINGS
    uint64_t bits[4] = {0};
    want(bits, counter);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 16) == size);
    PURR_CHECK(u32_at(p, 36) == 2u); // The entities are always there
    const uint8_t *rows = NULL;
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, counter, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    Counter read;
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.ticks == seen_ticks);
    uint32_t length = 0;
    const uint8_t *label = strings_entry(p, size, read.label.at, &length);
    PURR_CHECK(label && length == 7u && memcmp(label, "counted", 7) == 0);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, tally, &count, NULL) == NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, shelf, &count, NULL) == NULL);
    PURR_CHECK(size < whole);
    const uint32_t small = size;

    // Beside it, a type it hasn't: the entities where they are, the type alone, and the frame's packet untouched
    uint64_t other[4] = {0};
    want(other, tally);
    uint32_t more_size = 0;
    const uint8_t *more = purr_embed_view_more(e, other, types, &more_size);
    PURR_REQUIRE(more != NULL && more != p && u32_at(more, 16) == more_size);
    PURR_CHECK(u32_at(more, 36) == 2u && memcmp(more + PURR_PACKET_HEADER, p + PURR_PACKET_HEADER, 2u * PURR_PACKET_ENTITY) == 0);
    const float level = tally_level(more, more_size);
    PURR_CHECK(level > 0.0f && section(more, more_size, PURR_PACKET_COMPONENT, counter, &count, NULL) == NULL);
    uint32_t unmoved = 0;
    PURR_CHECK(purr_embed_view(e, &unmoved) == p && unmoved == small && section(p, size, PURR_PACKET_SINGLETON, tally, &count, NULL) == NULL);
    PURR_CHECK(!purr_embed_view_more(e, NULL, types, &more_size) && more_size == 0u);

    // Asked for after the frame: the same frame's packet again, with the singleton and the counter as it was
    want(bits, tally);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size > small && u32_at(p, 36) == 2u);
    values = section(p, size, PURR_PACKET_COMPONENT, counter, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    Counter again;
    memcpy(&again, values, sizeof again);
    PURR_CHECK(again.ticks == read.ticks && again.presses == read.presses);
    const uint8_t *value = section(p, size, PURR_PACKET_SINGLETON, tally, &count, NULL);
    PURR_CHECK(value != NULL && count == 1u && tally_level(p, size) == level);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, shelf, &count, NULL) == NULL);

    // An event nothing hears isn't kept; one that is, is in its frame's packet, and in that packet written again
    uint32_t unheard = 0;
    for (int frame = 0; frame < 30; frame++) {
        frames(e, 1, NULL);
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        unheard += heard_of(p, size, ticked);
    }
    PURR_CHECK(unheard == 0u);
    want(bits, (int32_t)ticked);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    uint32_t heard = 0, kept = 0, later = 0;
    for (int frame = 0; frame < 30; frame++) {
        frames(e, 1, NULL);
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        const uint32_t now = heard_of(p, size, ticked);
        if (!now) continue;
        heard += now;
        PURR_CHECK(purr_embed_view_again(e));
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        kept += heard_of(p, size, ticked);
        frames(e, 1, NULL); // ...and never in the next frame's
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        later += heard_of(p, size, ticked);
        frame++;
    }
    PURR_CHECK(heard >= 1u && kept == heard && later == 0u);

    // A request may end the match: its frame's packet isn't written again
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(!purr_embed_view_again(e) && !purr_embed_view_more(e, bits, types, &more_size));

    // Everything again: with no bits, and for types past those said
    purr_embed_view_want(e, NULL, 0, NULL, NULL, 0);
    char *argv2[] = {program, (char *)"--start"};
    purr_embed_destroy(e);
    e = start(2, argv2);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, shelf, &count, NULL) != NULL); // The next game starts with all
    uint64_t none[1] = {0};
    purr_embed_view_want(e, none, 1u, NULL, NULL, 0); // Only the first type is said, and not read: every other is
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, shelf, &count, NULL) != NULL || shelf == 0);
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, counter, &count, NULL) != NULL || counter == 0);
    purr_embed_destroy(e);
}

// A local singleton, which no match holds, is in the packet as any singleton once the other program reads it: a
// SINGLETON section of its own type, its list's handle the packet's (a data struct of dev.purrnet.cheetah.generated's reads it so)
PURR_TEST(embed_view_carries_local_singletons)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    const int32_t counter = type_named("Counter"), glance = type_named("Glance");
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(counter >= 0 && glance >= 0 && types <= 256u);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, glance, &count, NULL) != NULL); // Everything, as nothing was said
    uint64_t bits[4] = {0};
    want(bits, counter);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON, glance, &count, NULL) == NULL); // Not read: left out
    want(bits, glance);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    const uint8_t *value = section(p, size, PURR_PACKET_SINGLETON, glance, &count, NULL);
    PURR_REQUIRE(value != NULL && count == 1u);
    Glance read;
    memcpy(&read, value, sizeof read);
    PURR_CHECK(read.frames >= 3);
    uint32_t length = 0;
    const uint8_t *first = strings_entry(p, size, read.first.at, &length);
    PURR_REQUIRE(first != NULL && length == 3u * sizeof(int32_t));
    int32_t items[3];
    memcpy(items, first, sizeof items);
    PURR_CHECK(items[0] == 1 && items[1] == 2 && items[2] == 3);
    PURR_CHECK(section(p, size, PURR_PACKET_SINGLETON_LOCAL, glance, &count, NULL) == NULL); // Not a match singleton's part
    purr_embed_destroy(e);
}

// The packet's Later (embed.purr), as the last frame's packet, or the one written again, has it
static Later later_read(purr_embed *e)
{
    Later read;
    memset(&read, 0xFF, sizeof read);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *value = p ? section(p, size, PURR_PACKET_SINGLETON, type_named("Later"), &count, NULL) : NULL;
    if (value && count == 1u) memcpy(&read, value, sizeof read);
    return read;
}

// An [Embed] view runs when the other program asks, after the frame's views and on what they left, and never in a
// frame; the frame's packet, written again when `rebuild` is true, has what it did.
PURR_TEST(embed_late_views_run_when_asked)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 3, NULL);
    Later read = later_read(e);
    const int32_t first = read.frames;
    PURR_CHECK(first >= 1 && read.late == 0 && read.saw == 0); // The frames ran Framing, and not Late
    PURR_CHECK(purr_embed_late_views(e, NULL, 0, true));
    read = later_read(e);
    PURR_CHECK(read.frames == first && read.late == 1 && read.saw == first); // The same frame's, with Late's work
    frames(e, 2, NULL);
    read = later_read(e);
    PURR_CHECK(read.frames == first + 2 && read.late == 1); // Frames don't run it
    PURR_CHECK(purr_embed_late_views(e, NULL, 0, true));
    PURR_CHECK(purr_embed_late_views(e, NULL, 0, true)); // As often as it's asked
    read = later_read(e);
    PURR_CHECK(read.late == 3 && read.saw == first + 2);
    // A request since the frame: its worlds may be gone, and nothing runs
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(!purr_embed_late_views(e, NULL, 0, true));
    purr_embed_destroy(e);
    PURR_CHECK(!purr_embed_late_views(e, NULL, 0, true)); // Nor once it's gone
}

// The packet's Passes (embed.purr), as the last packet written has it
static Passes passes_read(purr_embed *e)
{
    Passes read;
    memset(&read, 0xFF, sizeof read);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *value = p ? section(p, size, PURR_PACKET_SINGLETON, type_named("Passes"), &count, NULL) : NULL;
    if (value && count == 1u) memcpy(&read, value, sizeof read);
    return read;
}

static uint32_t local_field(int32_t type, const char *name);

// A native pass runs when the other program asks for it, on the frame's worlds and what was written since, in its
// number's order, and never in a frame; the packet written again has what it did
PURR_TEST(embed_view_passes_run_in_order)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 2, NULL);
    PURR_CHECK(purr_embed_view_passes(e) == 2u);
    Passes read = passes_read(e);
    PURR_CHECK(read.runs == 0 && read.first == 0 && read.second == 0); // Frames don't run them
    // What the other program's views wrote before the first pass, which reads it
    const int32_t passes = type_named("Passes");
    const int32_t asked = 3;
    PURR_REQUIRE(local_field(passes, "asked") != UINT32_MAX);
    PURR_CHECK(purr_embed_local_field(e, (uint32_t)passes, local_field(passes, "asked"), 0, 0, &asked, sizeof asked));
    PURR_CHECK(purr_embed_view_pass(e, 1));
    read = passes_read(e);
    PURR_CHECK(read.runs == 1 && read.first == 30 && read.second == 0);
    PURR_CHECK(purr_embed_view_pass(e, 2));
    read = passes_read(e);
    PURR_CHECK(read.runs == 2 && read.first == 30 && read.second == 31);
    PURR_CHECK(!purr_embed_view_pass(e, 0)); // No pass the game hasn't
    PURR_CHECK(!purr_embed_view_pass(e, 3));
    frames(e, 1, NULL);
    PURR_CHECK(passes_read(e).runs == 2); // Nor in a frame
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(!purr_embed_view_pass(e, 1)); // The frame's worlds may be gone
    purr_embed_destroy(e);
    PURR_CHECK(!purr_embed_view_pass(e, 1));
    PURR_CHECK(purr_embed_view_passes(e) == 0u);
}

// The Tally's level (embed.purr's Rise: it grows each tick) in a packet: -1 where it has none
static float tally_level(const uint8_t *p, const uint32_t size)
{
    uint32_t count = 0;
    const uint8_t *value = p ? section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL) : NULL;
    Tally read;
    if (!value || count != 1u) return -1.0f;
    memcpy(&read, value, sizeof read);
    return read.level;
}

// The same writer produces both packets. Only the predicted one may use local correction errors.
static bool wrote_verified;

static void track_view(const void *world, const void *previous, float alpha, const void *local, uint32_t tick, purr_packet *out)
{
    wrote_verified = out->verified;
    purr_game_embed.view(world, previous, alpha, local, tick, out);
}

// The frame's packet of the world the server confirmed, for a plain view's [Verified] values: laid out as the frame's,
// the confirmed tick's values (never ahead of the frame's), without events, written as often as asked
PURR_TEST(embed_view_verified_is_the_confirmed_world)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed_game writer = purr_game_embed;
    writer.view = track_view;
    purr_host_game game = purr_host_game_api;
    game.embed = &writer;
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &game, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    frames(e, 12, NULL);
    PURR_CHECK(!wrote_verified);
    uint32_t size = 0, confirmed_size = 0;
    const uint8_t *frame = purr_embed_view(e, &size);
    PURR_REQUIRE(frame != NULL);
    const float predicted = tally_level(frame, size);
    const uint8_t *confirmed = purr_embed_view_verified(e, &confirmed_size);
    PURR_REQUIRE(confirmed != NULL && confirmed_size > 0u);
    PURR_CHECK(wrote_verified);
    const float level = tally_level(confirmed, confirmed_size);
    PURR_CHECK(level > 0.0f && level <= predicted); // Confirmed ticks have risen, and are no later than predicted ones
    uint32_t events = 0;
    PURR_CHECK(section(confirmed, confirmed_size, PURR_PACKET_EVENTS, 0, &events, NULL) == NULL || events == 0u);
    // The frame's packet is as it was, and asking again writes the same
    PURR_CHECK(purr_embed_view(e, &size) == frame && tally_level(frame, size) == predicted);
    uint32_t again_size = 0;
    const uint8_t *again = purr_embed_view_verified(e, &again_size);
    PURR_CHECK(again != NULL && again_size == confirmed_size && tally_level(again, again_size) == level);
    // A request since the frame: its worlds may be gone
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_view_verified(e, &again_size) == NULL && again_size == 0u);
    purr_embed_destroy(e);
    PURR_CHECK(purr_embed_view_verified(e, &again_size) == NULL);
}

// Where the local fields `type` have their field `name`: its offset, or UINT32_MAX.
static uint32_t local_field(const int32_t type, const char *name)
{
    if (type < 0) return UINT32_MAX;
    const purr_layout_type *t = &purr_game_layout.types[type];
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (strcmp(t->fields[i].name, name) == 0) return t->fields[i].offset;
    }
    return UINT32_MAX;
}

// The schema names the packet's types, what they are, and the game's commands and scenes.
PURR_TEST(embed_schema)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    uint32_t size = 0;
    const char *schema = purr_embed_schema(e, &size);
    PURR_CHECK(schema != NULL && size == strlen(schema));
    char counter[96];
    snprintf(counter, sizeof counter, "{\"name\":\"Counter\",\"kind\":\"component\",\"size\":%u", (unsigned)sizeof(Counter));
    PURR_CHECK(strstr(schema, counter) != NULL);
    // A component's declared defaults, as its bytes: its text and lists empty
    Counter defaults;
    memset(&defaults, 0, sizeof defaults);
    defaults.rate = 2.5f;
    char hex[sizeof defaults * 2 + 16] = "\"defaults\":\"";
    for (size_t i = 0; i < sizeof defaults; i++) {
        snprintf(hex + strlen(hex), 3, "%02x", (unsigned)((const uint8_t *)&defaults)[i]);
    }
    PURR_CHECK(strstr(schema, hex) != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"label\",\"type\":\"string\",\"kind\":\"text\"") != NULL);
    PURR_CHECK(strstr(schema, "\"name\":\"marks\",\"type\":\"List<int>\",\"kind\":\"list\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"Tally\",\"kind\":\"singleton\"") != NULL);
    // A component no entity has yet is a component still, with its defaults (69.0f's bytes)
    const char *unplaced = strstr(schema, "{\"name\":\"Unplaced\",\"kind\":\"component\"");
    PURR_CHECK(unplaced != NULL && strstr(unplaced, "\"defaults\":\"00008a42\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"Bump\",\"kind\":\"command\"") != NULL);
    // An event another program hears is after the commands, and listed
    PURR_CHECK(strstr(schema, "{\"name\":\"Ticked\",\"kind\":\"event\"") != NULL);
    char events[64];
    snprintf(events, sizeof events, "\"events\":[{\"name\":\"Ticked\",\"type\":%u}]", (unsigned)purr_game_layout.type_count + 2u);
    PURR_CHECK(strstr(schema, events) != NULL);
    PURR_CHECK(strstr(schema, "\"scenes\":[\"Main\",\"Arena\"]") != NULL || strstr(schema, "\"Arena\"") != NULL);
    // A scene's tag says it's a scene, an ordinary component doesn't (before its fields)
    const char *main_tag = strstr(schema, "{\"name\":\"Main\",\"kind\":\"component\"");
    PURR_CHECK(main_tag != NULL);
    const char *main_fields = main_tag ? strstr(main_tag, "\"fields\"") : NULL;
    const char *main_scene = main_tag ? strstr(main_tag, "\"scene\":true") : NULL;
    PURR_CHECK(main_scene != NULL && main_scene < main_fields);
    const char *counter_tag = strstr(schema, counter);
    const char *counter_fields = counter_tag ? strstr(counter_tag, "\"fields\"") : NULL;
    const char *counter_scene = counter_tag ? strstr(counter_tag, "\"scene\":true") : NULL;
    PURR_CHECK(counter_fields != NULL && (counter_scene == NULL || counter_scene > counter_fields));
    purr_embed_destroy(e);
}

// The match's events, as this machine's local handlers hear them: each frame's packet has those heard since the last
// one, once as predicted and once confirmed, with their text and the entity they were sent to.
PURR_TEST(embed_heard_events)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    const uint32_t ticked = purr_game_layout.type_count + 2u; // After the commands, Bump and Rename
    int predicted = 0, verified = 0, last_tick = 0;
    bool targets = true, labels = true, ordered = true;
    for (int frame = 0; frame < 75; frame++) {
        frames(e, 1, NULL);
        uint32_t size = 0, count = 0;
        const uint8_t *p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        const uint8_t *records = section(p, size, PURR_PACKET_EVENTS, 0, &count, NULL);
        if (!records) continue;
        uint32_t at = 0;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t record = u32_at(records, at), type = u32_at(records, at + 4), flags = u32_at(records, at + 8);
            const uint32_t tick = u32_at(records, at + 12), place = u32_at(records, at + 32);
            PURR_REQUIRE(record >= PURR_PACKET_EVENT && record % 8u == 0u);
            if (type == ticked) {
                Ticked heard;
                memcpy(&heard, records + at + PURR_PACKET_EVENT, sizeof heard);
                if (flags == 1u) {
                    predicted++;
                    ordered &= (int)tick > last_tick;
                    last_tick = (int)tick;
                } else if (flags == 2u) {
                    verified++;
                }
                // Sent to the counter, which is among the packet's entities, at its handle
                targets &= place < u32_at(p, 36)
                           && memcmp(p + PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY, records + at + 16, sizeof(purr_entity)) == 0;
                uint32_t length = 0;
                const uint8_t *label = strings_entry(p, size, heard.label.at, &length);
                labels &= label && length == 7u && memcmp(label, "counted", 7) == 0 && heard.ticks % 10 == 0;
                // A list of text: its elements the packet's handles too
                const uint8_t *words = strings_entry(p, size, heard.words.at, &length);
                labels &= words && length == 2u * sizeof(purr_text);
                if (words) {
                    purr_text second;
                    memcpy(&second, words + sizeof second, sizeof second);
                    const uint8_t *b = strings_entry(p, size, second.at, &length);
                    labels &= b && length == 1u && b[0] == 'b';
                }
            }
            at += record;
        }
    }
    PURR_CHECK(predicted >= 3 && predicted <= 4); // 75 frames are 37 ticks: the counter's 10th, 20th and 30th
    PURR_CHECK(verified >= predicted - 1 && verified <= predicted);
    PURR_CHECK(targets);
    PURR_CHECK(labels);
    PURR_CHECK(ordered); // Each once, as heard
    purr_embed_destroy(e);
}

// A browser tab in the background goes on with the match while its page takes no packet: the next one it takes has the
// events of every frame since, each once and with its text, and the one after has none of them.
PURR_TEST(embed_events_wait_until_taken)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 75, NULL); // 37 ticks: the counter's 10th, 20th and 30th
    const uint32_t ticked = purr_game_layout.type_count + 2u; // After the commands, Bump and Rename
    for (int packet = 0; packet < 3; packet++) {
        uint32_t size = 0, count = 0, at = 0;
        const uint8_t *p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        const uint8_t *records = section(p, size, PURR_PACKET_EVENTS, 0, &count, NULL);
        int predicted = 0, verified = 0;
        for (uint32_t i = 0; records && i < count; i++) {
            Ticked heard;
            uint32_t length = 0;
            memcpy(&heard, records + at + PURR_PACKET_EVENT, sizeof heard);
            const uint8_t *label = strings_entry(p, size, heard.label.at, &length);
            PURR_CHECK(u32_at(records, at + 4) == ticked && label && length == 7u && memcmp(label, "counted", 7) == 0);
            PURR_CHECK(u32_at(records, at + 36) == 0u);
            if (u32_at(records, at + 8) == 1u) PURR_CHECK(heard.ticks == 10 * ++predicted);
            else PURR_CHECK(heard.ticks == 10 * ++verified);
            at += u32_at(records, at);
        }
        if (packet < 2) PURR_CHECK(predicted == 3 && verified >= 2); // The second is the same one, written again
        else PURR_CHECK(predicted == 0 && verified == 0);
        if (packet == 0) PURR_CHECK(purr_embed_view_again(e));
        else frames(e, 1, NULL);
    }
    purr_embed_destroy(e);
}

// The packet's Ticked events that were heard as predicted, and how many are heard again: the first one's place among its
// events, and its tick
typedef struct heard_ticked {
    uint32_t at, tick, count, again, text;
    bool whole; // Its text, its list and its entity's place are the packet's
} heard_ticked;

static heard_ticked ticked_of(const purr_embed *e)
{
    heard_ticked is = {.at = PURR_PACKET_NONE};
    uint32_t size = 0, count = 0, at = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *records = p ? section(p, size, PURR_PACKET_EVENTS, 0, &count, NULL) : NULL;
    uint32_t entries = 0;
    if (p) section(p, size, PURR_PACKET_STRINGS, 0, &entries, NULL);
    for (uint32_t i = 1, length = 0; i <= entries; i++, length = 0) {
        strings_entry(p, size, i, &length);
        is.text += length;
    }
    for (uint32_t i = 0; records && i < count; at += u32_at(records, at), i++) {
        const uint32_t flags = u32_at(records, at + 8), place = u32_at(records, at + 32);
        PURR_CHECK(u32_at(records, at + 36) == 0u);
        is.again += (flags & PURR_PACKET_EVENT_AGAIN) != 0;
        if (u32_at(records, at + 4) != purr_game_layout.type_count + 2u || !(flags & 1u)) continue;
        is.count++;
        if (is.at != PURR_PACKET_NONE) continue;
        is.at = i;
        is.tick = u32_at(records, at + 12);
        Ticked heard;
        memcpy(&heard, records + at + PURR_PACKET_EVENT, sizeof heard);
        uint32_t label_size = 0, words_size = 0, word_size = 0;
        const uint8_t *label = strings_entry(p, size, heard.label.at, &label_size);
        const uint8_t *words = strings_entry(p, size, heard.words.at, &words_size);
        purr_text second = {0};
        if (words && words_size == 2u * sizeof second) memcpy(&second, words + sizeof second, sizeof second);
        const uint8_t *word = strings_entry(p, size, second.at, &word_size);
        is.whole = label && label_size == 7u && memcmp(label, "counted", 7) == 0 && word && word_size == 1u && word[0] == 'b'
                   && place < u32_at(p, 36)
                   && memcmp(p + PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY, records + at + 16, sizeof(purr_entity)) == 0;
    }
    return is;
}

// An event the other program can't show yet, as its entity's level is loading, is in the next frame's packet again, with
// its text and lists, for as long as it asks, and what was heard beside it isn't
PURR_TEST(embed_events_heard_again)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    purr_embed_hear_again(e, &(uint32_t){0}, 1); // With none there yet
    heard_ticked is = {.at = PURR_PACKET_NONE};
    for (int frame = 0; frame < 60 && !is.count; frame++) {
        frames(e, 1, NULL);
        is = ticked_of(e);
    }
    PURR_REQUIRE(is.count == 1u && is.whole && !is.again);
    const uint32_t tick = is.tick;
    uint32_t alone = 0, beside = 0;
    for (int frame = 0; frame < 60; frame++) {
        purr_embed_hear_again(e, &is.at, 1);
        frames(e, 1, NULL);
        is = ticked_of(e);
        PURR_CHECK(is.again == 1u && is.at == 0u && is.tick == tick && is.whole); // First, as it was heard before the others
        if (is.count > 1u) beside++;
        else if (!alone) alone = is.text;
        else PURR_CHECK(alone == is.text); // The text of what was heard beside it is gone with that
        PURR_CHECK(purr_embed_view_again(e)); // The same frame's: no more of it, and no less
        const heard_ticked same = ticked_of(e);
        PURR_CHECK(same.again == 1u && same.count == is.count && same.whole);
    }
    PURR_CHECK(alone && beside >= 2u);
    frames(e, 1, NULL);
    PURR_CHECK(ticked_of(e).again == 0u); // Not asked for: heard

    // Nothing of a match that ended is heard in the next one
    is.count = 0;
    for (int frame = 0; frame < 60 && !is.count; frame++) {
        frames(e, 1, NULL);
        is = ticked_of(e);
    }
    PURR_REQUIRE(is.count != 0u);
    purr_embed_hear_again(e, &is.at, 1);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0));
    for (int frame = 0; frame < 10; frame++) {
        frames(e, 1, NULL);
        PURR_CHECK(ticked_of(e).again == 0u);
    }
    purr_embed_destroy(e);
}

// Lists, maps, sets and grids, what they hold the packet's too: a singleton's, as STRINGS lays them out.
PURR_TEST(embed_containers)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 10, NULL);
    uint32_t size = 0, count = 0, length = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *at = section(p, size, PURR_PACKET_SINGLETON, type_named("Shelf"), &count, NULL);
    PURR_REQUIRE(at != NULL);
    Shelf shelf;
    memcpy(&shelf, at, sizeof shelf);
    // List<string>: handles of text
    const uint8_t *words = strings_entry(p, size, shelf.words.at, &length);
    PURR_REQUIRE(words && length == 2u * sizeof(purr_text));
    purr_text word;
    memcpy(&word, words + sizeof word, sizeof word);
    const uint8_t *unity = strings_entry(p, size, word.at, &length);
    PURR_CHECK(unity && length == 5u && memcmp(unity, "unity", 5) == 0);
    // List<Note>: structs whose text is a handle
    const uint8_t *notes = strings_entry(p, size, shelf.notes.at, &length);
    PURR_REQUIRE(notes && length == sizeof(Note));
    Note note;
    memcpy(&note, notes, sizeof note);
    const uint8_t *first = strings_entry(p, size, note.text.at, &length);
    PURR_CHECK(note.at == 3 && first && length == 5u && memcmp(first, "first", 5) == 0);
    // Map<string, int>: count, 0, keys (to 8 bytes), values, as they were added
    uint32_t handle;
    memcpy(&handle, &shelf.counts, sizeof handle);
    const uint8_t *counts = strings_entry(p, size, handle, &length);
    PURR_REQUIRE(counts && length == 8u + 2u * sizeof(purr_text) + 2u * 4u && u32_at(counts, 0) == 2u);
    purr_text key;
    memcpy(&key, counts + 8u + sizeof key, sizeof key);
    const uint8_t *pears = strings_entry(p, size, key.at, &length);
    PURR_CHECK(pears && length == 5u && memcmp(pears, "pears", 5) == 0);
    const uint32_t values = 8u + 2u * (uint32_t)sizeof(purr_text);
    PURR_CHECK(u32_at(counts, values) == 2u && u32_at(counts, values + 4u) == 5u);
    // Set<int>: count, 0, keys
    memcpy(&handle, &shelf.ids, sizeof handle);
    const uint8_t *ids = strings_entry(p, size, handle, &length);
    PURR_CHECK(ids && length == 16u && u32_at(ids, 0) == 2u && u32_at(ids, 8) == 7u && u32_at(ids, 12) == 9u);
    // Grid2<byte>: its shape and size, then the one chunk it has, holding the cell set
    const uint8_t *cells = strings_entry(p, size, shelf.cells.at, &length);
    PURR_REQUIRE(cells && length >= 48u + 16u);
    PURR_CHECK(u32_at(cells, 0) == 2u && u32_at(cells, 4) == 1u && u32_at(cells, 20) == 100u && u32_at(cells, 24) == 50u);
    PURR_CHECK(u32_at(cells, 32) == 1u); // One chunk
    const uint32_t sx = u32_at(cells, 8), sy = u32_at(cells, 12);
    PURR_CHECK((int32_t)u32_at(cells, 48) == 70 >> sx && (int32_t)u32_at(cells, 52) == 40 >> sy);
    const uint32_t place = (70u & ((1u << sx) - 1u)) | (40u & ((1u << sy) - 1u)) << sx;
    PURR_CHECK(cells[48u + 16u + place] == 6u);
    purr_embed_destroy(e);
}

// A value for purr_embed_local_value as the other program writes one: its bytes, then what follows them (a count, its
// {offset, length} entries, their bytes), each entry's handle its place + 1
typedef struct given_value {
    uint8_t held[8192];
    uint32_t held_size;
    uint32_t entries[64][2];
    uint32_t count;
} given_value;

static uint32_t given_entry(given_value *g, const void *bytes, const uint32_t size)
{
    PURR_CHECK(g->count < 64u && g->held_size + size <= sizeof g->held);
    if (g->count >= 64u || g->held_size + size > sizeof g->held) return 0u;
    memcpy(g->held + g->held_size, bytes, size);
    g->entries[g->count][0] = g->held_size;
    g->entries[g->count][1] = size;
    g->held_size += size;
    return ++g->count;
}

static uint32_t given_text(given_value *g, const char *text)
{
    return given_entry(g, text, (uint32_t)strlen(text));
}

// `value` (`size` bytes) and what follows it into `out`: the whole size
static uint32_t given_bytes(const given_value *g, const void *value, const uint32_t size, uint8_t *out)
{
    memcpy(out, value, size);
    memcpy(out + size, &g->count, 4);
    memcpy(out + size + 4u, g->entries, (size_t)g->count * 8u);
    memcpy(out + size + 4u + g->count * 8u, g->held, g->held_size);
    return size + 4u + g->count * 8u + g->held_size;
}

// The text a packet's handle names, compared with `text`
static bool packet_text(const uint8_t *p, const uint32_t size, const purr_handle handle, const char *text)
{
    uint32_t length = 0;
    const uint8_t *at = strings_entry(p, size, handle, &length);
    return at && length == strlen(text) && memcmp(at, text, length) == 0;
}

// The other program writes local state as local code would (purr_embed_local_value): a local singleton of the game's
// whole, its text, lists of text and of structs, a map, a set, a grid in chunks of another size and of its own, T?
// fields, a nested struct and an array, which the next frame's views see (Desking doubles the count) and the packet
// has; text it leaves (PURR_EMBED_KEEP) as it was, a bool or a char that's no value its zero; a component's local
// fields by its entity; and everything refused leaves everything as it was.
PURR_TEST(embed_local_values_are_written)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    const int32_t desk_type = type_named("Desk");
    PURR_REQUIRE(desk_type >= 0);
    const uint64_t hash = purr_game_api.hash;

    given_value g = {0};
    Desk d;
    memset(&d, 0, sizeof d);
    d.count = 21;
    d.title.at = 0xFFFFFFFFu; // Left as it is: "desk"
    purr_text words[2] = {{given_text(&g, "alpha")}, {given_text(&g, "beta")}};
    d.words.at = given_entry(&g, words, sizeof words);
    Note note;
    memset(&note, 0, sizeof note);
    note.text.at = given_text(&g, "a note");
    note.at = 4;
    d.notes.at = given_entry(&g, &note, sizeof note);
    uint8_t scores[8u + 2u * sizeof(purr_text) + 8u] = {0};
    const uint32_t two = 2u;
    memcpy(scores, &two, 4);
    purr_text keys[2] = {{given_text(&g, "a")}, {given_text(&g, "bb")}};
    memcpy(scores + 8u, keys, sizeof keys);
    const int32_t score_values[2] = {1, 2};
    memcpy(scores + 8u + sizeof keys, score_values, sizeof score_values);
    const uint32_t scores_handle = given_entry(&g, scores, sizeof scores);
    memcpy(&d.scores, &scores_handle, 4);
    uint8_t ids[16] = {0};
    const int32_t id_values[2] = {3, 5};
    memcpy(ids, &two, 4);
    memcpy(ids + 8u, id_values, sizeof id_values);
    const uint32_t ids_handle = given_entry(&g, ids, sizeof ids);
    memcpy(&d.ids, &ids_handle, 4);
    // A grid in chunks of 2 by 2, which isn't the game's: its one chunk at (2, 3) has cells (4, 6) and (5, 7)
    uint8_t cells[48 + 16 + 8] = {0};
    const int32_t head[12] = {2, 1, 1, 1, 0, 10, 10, 0, 1, 0, 0, 0};
    memcpy(cells, head, sizeof head);
    const int32_t place[3] = {2, 3, 0};
    memcpy(cells + 48, place, sizeof place);
    cells[48 + 16 + 0] = 1;
    cells[48 + 16 + 3] = 9;
    d.cells.at = given_entry(&g, cells, sizeof cells);
    const uint8_t seven = 7;
    memcpy(&d.on, &seven, 1); // No bool's: false
    d.letter = 0xD800;        // Half a UTF-16 pair: no character
    d.best.ok = true;
    d.best.value = 5;
    d.maybe.ok = true;
    d.maybe.value.at = given_text(&g, "maybe");
    d.pinned.text.at = given_text(&g, "pin");
    d.pinned.at = 8;
    d.row.at[0] = 1;
    d.row.at[1] = 2;
    d.row.at[2] = 3;
    static uint8_t bytes[16384];
    const uint32_t size = given_bytes(&g, &d, sizeof d, bytes);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, size));
    frames(e, 1, NULL);

    uint32_t psize = 0, count = 0, length = 0;
    const uint8_t *p = purr_embed_view(e, &psize);
    const uint8_t *at = section(p, psize, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(at != NULL && count == 1u);
    Desk read;
    memcpy(&read, at, sizeof read);
    PURR_CHECK(read.count == 21 && read.copied == 42); // The view saw it, the frame after
    PURR_CHECK(packet_text(p, psize, read.title.at, "desk"));
    const uint8_t *list = strings_entry(p, psize, read.words.at, &length);
    PURR_REQUIRE(list && length == 2u * sizeof(purr_text));
    purr_text word[2];
    memcpy(word, list, sizeof word);
    PURR_CHECK(packet_text(p, psize, word[0].at, "alpha") && packet_text(p, psize, word[1].at, "beta"));
    list = strings_entry(p, psize, read.notes.at, &length);
    PURR_REQUIRE(list && length == sizeof(Note));
    Note note_read;
    memcpy(&note_read, list, sizeof note_read);
    PURR_CHECK(note_read.at == 4 && packet_text(p, psize, note_read.text.at, "a note"));
    uint32_t handle;
    memcpy(&handle, &read.scores, sizeof handle);
    const uint8_t *map = strings_entry(p, psize, handle, &length);
    PURR_REQUIRE(map && length == sizeof scores && u32_at(map, 0) == 2u);
    purr_text key[2];
    memcpy(key, map + 8u, sizeof key);
    PURR_CHECK(packet_text(p, psize, key[0].at, "a") && packet_text(p, psize, key[1].at, "bb"));
    PURR_CHECK(u32_at(map, 8u + sizeof key) == 1u && u32_at(map, 12u + sizeof key) == 2u);
    memcpy(&handle, &read.ids, sizeof handle);
    const uint8_t *set = strings_entry(p, psize, handle, &length);
    PURR_CHECK(set && length == 16u && u32_at(set, 0) == 2u && u32_at(set, 8) == 3u && u32_at(set, 12) == 5u);
    // The grid, as the game keeps it: its size, and the two cells in the one chunk of its own they're in
    const uint8_t *grid = strings_entry(p, psize, read.cells.at, &length);
    PURR_REQUIRE(grid && length >= 48u + 16u);
    PURR_CHECK(u32_at(grid, 20) == 10u && u32_at(grid, 24) == 10u && u32_at(grid, 32) == 1u);
    const uint32_t sx = u32_at(grid, 8), sy = u32_at(grid, 12);
    PURR_CHECK(sx >= 3u && sy >= 3u); // Chunks of the game's own, which hold both cells
    PURR_CHECK(grid[48u + 16u + (4u | 6u << sx)] == 1u && grid[48u + 16u + (5u | 7u << sx)] == 9u);
    uint8_t on;
    memcpy(&on, &read.on, 1);
    PURR_CHECK(on == 0u && read.letter == 0);
    PURR_CHECK(read.best.ok && read.best.value == 5);
    PURR_CHECK(read.maybe.ok && packet_text(p, psize, read.maybe.value.at, "maybe"));
    PURR_CHECK(read.pinned.at == 8 && packet_text(p, psize, read.pinned.text.at, "pin"));
    PURR_CHECK(read.row.at[0] == 1 && read.row.at[1] == 2 && read.row.at[2] == 3);
    PURR_CHECK(purr_game_api.hash == hash);
    // Written again as it is: taken, and the same
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, size));
    frames(e, 2, NULL);
    p = purr_embed_view(e, &psize);
    at = section(p, psize, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(at != NULL);
    memcpy(&read, at, sizeof read);
    PURR_CHECK(read.count == 21);

    // Refused, each leaving all of it as it was: text that isn't UTF-8, a handle past what follows, too few bytes, a
    // type that's no local state, a grid that isn't one, and a component's local fields with no entity
    given_value bad = {0};
    Desk wrong = d;
    wrong.count = 99;
    wrong.title.at = given_text(&bad, "\xC3");
    wrong.words.at = 0;
    wrong.notes.at = 0;
    memset(&wrong.scores, 0, sizeof wrong.scores);
    memset(&wrong.ids, 0, sizeof wrong.ids);
    wrong.cells.at = 0;
    wrong.maybe.ok = false;
    wrong.maybe.value.at = 0;
    wrong.pinned.text.at = 0;
    uint32_t n = given_bytes(&bad, &wrong, sizeof wrong, bytes);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, n));
    wrong.title.at = 7u;
    n = given_bytes(&bad, &wrong, sizeof wrong, bytes);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, n));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, (uint32_t)sizeof wrong - 1u));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)type_named("Counter"), 0, 0, bytes, n));
    PURR_CHECK(!purr_embed_local_value(e, 1000000u, 0, 0, bytes, n));
    wrong.title.at = 0;
    const int32_t bad_head[12] = {3, 1, 1, 1, 0, 10, 10, 0, 1, 0, 0, 0}; // A Grid3's, for a Grid2
    uint8_t bad_cells[48 + 16 + 8] = {0};
    memcpy(bad_cells, bad_head, sizeof bad_head);
    given_value bad_grid = {0};
    wrong.cells.at = given_entry(&bad_grid, bad_cells, sizeof bad_cells);
    n = given_bytes(&bad_grid, &wrong, sizeof wrong, bytes);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, n));
    frames(e, 1, NULL);
    p = purr_embed_view(e, &psize);
    at = section(p, psize, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(at != NULL);
    memcpy(&read, at, sizeof read);
    PURR_CHECK(read.count == 21 && packet_text(p, psize, read.title.at, "desk") && read.pinned.at == 8);

    // A grid in the game's own chunks, copied whole: the cell (1, 2) of the chunk at the start
    const uint32_t chunk_bytes = 1u << (sx + sy);
    static uint8_t own[48 + 16 + 8192];
    memset(own, 0, sizeof own);
    const int32_t own_head[12] = {2, 1, (int32_t)sx, (int32_t)sy, 0, 0, 0, 0, 1, 0, 0, 0};
    memcpy(own, own_head, sizeof own_head);
    own[48 + 16 + (1u | 2u << sx)] = 7;
    given_value whole = {0};
    Desk again = d;
    memset(&again, 0, sizeof again);
    again.count = 3;
    again.title.at = given_text(&whole, "titled");
    again.cells.at = given_entry(&whole, own, 48u + 16u + chunk_bytes);
    n = given_bytes(&whole, &again, sizeof again, bytes);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, n));
    frames(e, 1, NULL);
    p = purr_embed_view(e, &psize);
    at = section(p, psize, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(at != NULL);
    memcpy(&read, at, sizeof read);
    PURR_CHECK(read.count == 3 && read.copied == 6 && packet_text(p, psize, read.title.at, "titled"));
    PURR_CHECK(read.words.at == 0 && !read.best.ok && !read.maybe.ok); // Empty, as given
    grid = strings_entry(p, psize, read.cells.at, &length);
    PURR_REQUIRE(grid && length >= 48u + 16u + chunk_bytes);
    PURR_CHECK(u32_at(grid, 20) == 0u && u32_at(grid, 32) == 1u && grid[48u + 16u + (1u | 2u << sx)] == 7u);

    // A component's local fields, by its entity: text and a number, which Holding reads the next frame
    const uint8_t *rows = NULL;
    PURR_REQUIRE(section(p, psize, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows) && count == 1u);
    uint64_t entity[2];
    memcpy(entity, p + PURR_PACKET_HEADER + u32_at(rows, 0) * PURR_PACKET_ENTITY, sizeof entity);
    const int32_t locals = type_named("Counter local");
    PURR_REQUIRE(locals >= 0);
    const uint32_t local_size = purr_game_layout.types[locals].size;
    static uint8_t local_value[1024];
    PURR_REQUIRE(local_size <= sizeof local_value);
    memset(local_value, 0, sizeof local_value);
    given_value counter_given = {0};
    const int32_t number = 41;
    memcpy(local_value + local_field(locals, "number"), &number, sizeof number);
    const uint64_t given_note = given_text(&counter_given, "given");
    memcpy(local_value + local_field(locals, "note"), &given_note, sizeof given_note);
    n = given_bytes(&counter_given, local_value, local_size, bytes);
    PURR_CHECK(held_note == 4 && held_number == 0); // As declared: "kept", and no number
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)locals, 0, 0, bytes, n)); // No entity
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)locals, entity[0], entity[1], bytes, n));
    frames(e, 1, NULL);
    PURR_CHECK(held_note == 5 && held_number == 41);
    PURR_CHECK(purr_game_api.hash == hash);
    purr_embed_destroy(e);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, size)); // No embed
}

// The other program's own mesh, material and sound in local fields of those types (purr_embed_local_object): the
// game reads nothing of them, holds each, and hands its number to its C as it was given (Holding). A component's
// wants its entity, and no other field or place inside one takes an object; 0 is none again.
PURR_TEST(embed_local_objects_are_held)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *rows = NULL;
    PURR_REQUIRE(p && section(p, size, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows) && count == 1u);
    uint64_t key[2];
    memcpy(key, p + PURR_PACKET_HEADER + u32_at(rows, 0) * PURR_PACKET_ENTITY, sizeof key);
    const int32_t locals = type_named("Counter local");
    const uint32_t shape = local_field(locals, "shape"), look = local_field(locals, "look"), ding = local_field(locals, "ding");
    const uint32_t number = local_field(locals, "number");
    PURR_REQUIRE(locals >= 0 && shape != UINT32_MAX && look != UINT32_MAX && ding != UINT32_MAX && number != UINT32_MAX);
    PURR_CHECK(held_shape.id == 0u && held_look.id == 0u && held_ding.id == 0u); // None given yet

    PURR_CHECK(!purr_embed_local_object(e, (uint32_t)locals, number, key[0], key[1], 11));     // A number's field
    PURR_CHECK(!purr_embed_local_object(e, (uint32_t)locals, shape + 4u, key[0], key[1], 11)); // Inside a field
    PURR_CHECK(!purr_embed_local_object(e, (uint32_t)locals, shape, 0, 0, 11));                // No entity
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 0u && held_number == 0);

    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, shape, key[0], key[1], 11));
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 0u && held_ding.id == 0u);
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, look, key[0], key[1], 12));
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, ding, key[0], key[1], 13));
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 12u && held_ding.id == 13u);
    PURR_CHECK(held_note == 4 && held_number == 0); // The fields beside them, as they were

    // None again
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, look, key[0], key[1], 0));
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 0u && held_ding.id == 13u);
    purr_embed_destroy(e);
    PURR_CHECK(!purr_embed_local_object(e, (uint32_t)locals, shape, key[0], key[1], 11)); // No embed
}

// Whether what purr_embed_log_next gives now has a line of `kind` whose text holds `part`.
static bool said(const uint32_t kind, const char *part)
{
    bool found = false;
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        PURR_CHECK(line.size == strlen(line.text));
        found = found || (line.kind == kind && strstr(line.text, part) != NULL);
    }
    return found;
}

// Whether what purr_embed_log_next gives now has the line `text` of `kind` and `weight` (a Debug.Log, or an error),
// said in `file` at `at`
static bool said_at(const uint32_t kind, const uint32_t weight, const char *text, const char *file, const uint32_t at)
{
    bool found = false;
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        const size_t whole = strlen(line.file), end = strlen(file);
        found = found || (line.kind == kind && line.weight == weight && strcmp(line.text, text) == 0 && line.line == at
                          && whole >= end && strcmp(line.file + whole - end, file) == 0);
    }
    return found;
}

// What was said is let go of
static void heard(void)
{
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {}
}

// Outside a match a local singleton is in the packet too, as the local state is there before a match and after one:
// the other program reads it, and writes it from what it holds. L leaves the match (Leaving).
PURR_TEST(embed_local_singletons_outside_a_match)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    purr_embed_input input;
    memset(&input, 0, sizeof input);
    hold_key(&input, 11, true); // l
    frames(e, 1, &input);
    hold_key(&input, 11, false);
    frames(e, 5, &input);
    const int32_t glance = type_named("Glance"), desk_type = type_named("Desk");
    PURR_REQUIRE(glance >= 0 && desk_type >= 0);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && size >= 24u);
    PURR_CHECK((u32_at(p, 20) & 1u) == 0u); // Not in a match
    const uint8_t *value = section(p, size, PURR_PACKET_SINGLETON, glance, &count, NULL);
    PURR_REQUIRE(value != NULL && count == 1u);
    Glance glanced;
    memcpy(&glanced, value, sizeof glanced);
    PURR_CHECK(glanced.frames >= 16); // Glancing ran in and out of the match
    uint32_t length = 0;
    const uint8_t *first = strings_entry(p, size, glanced.first.at, &length);
    PURR_CHECK(first != NULL && length == 3u * sizeof(int32_t));

    // Written there, its text left as it is: read back at once, and Desking sees it the next frame
    given_value g = {0};
    Desk d;
    memset(&d, 0, sizeof d);
    d.count = 5;
    d.title.at = 0xFFFFFFFFu;
    static uint8_t bytes[4096];
    const uint32_t n = given_bytes(&g, &d, sizeof d, bytes);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)desk_type, 0, 0, bytes, n));
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    value = section(p, size, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(value != NULL && count == 1u);
    Desk read;
    memcpy(&read, value, sizeof read);
    PURR_CHECK(read.count == 5 && packet_text(p, size, read.title.at, "desk"));
    frames(e, 1, &input);
    p = purr_embed_view(e, &size);
    value = section(p, size, PURR_PACKET_SINGLETON, desk_type, &count, NULL);
    PURR_REQUIRE(value != NULL);
    memcpy(&read, value, sizeof read);
    PURR_CHECK(read.copied == 10);
    purr_embed_destroy(e);
}

// The layout's second type named `name`: a component's local placement, after the component itself, or -1
static int32_t placement_named(const char *name)
{
    bool first = false;
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) != 0) continue;
        if (first) return (int32_t)i;
        first = true;
    }
    return -1;
}

// What the packet says of its entity `place`: its handle, flags and parent
static void entity_of(const uint8_t *p, const uint32_t place, uint64_t key[2], uint32_t *flags, uint32_t *parent)
{
    const uint32_t at = PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY;
    memcpy(key, p + at, 2u * sizeof *key);
    *flags = u32_at(p, at + 16);
    *parent = u32_at(p, at + 24);
}

static void press(purr_embed *e, const unsigned key)
{
    purr_embed_input input;
    memset(&input, 0, sizeof input);
    hold_key(&input, key, true);
    frames(e, 1, &input);
    hold_key(&input, key, false);
    frames(e, 1, &input);
}

// This machine's local entities (S lights a spark and its child, Lighting), which the packet carries once the other
// program shows them (purr_embed_view_want's `local`, by a component they have): after the match's entities, flagged
// local, a local parent's place theirs, in the sections of their components beside the match's rows (Mark), with
// their text and lists; written whole by the component's own type (purr_embed_local_value), which the next frame's
// views see (Sparking); refusals leave everything; D puts them out, and they're shown outside a match too. The
// match's own state is as it was.
PURR_TEST(embed_local_entities_are_shown_and_written)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    const int32_t spark = type_named("Spark"), mark = type_named("Mark"), counter = type_named("Counter");
    const int32_t placed = placement_named("Spark");
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(spark >= 0 && mark >= 0 && counter >= 0 && placed > spark && types <= 256u);
    const uint64_t hash = purr_game_api.hash;

    // The schema says which is the component and which its local placement, which the packet never names
    uint32_t size = 0, count = 0;
    const char *schema = purr_embed_schema(e, &size);
    PURR_REQUIRE(schema != NULL);
    char said[160];
    snprintf(said, sizeof said, "{\"name\":\"Spark\",\"kind\":\"component\",\"size\":%u", (unsigned)sizeof(Spark));
    PURR_CHECK(strstr(schema, said) != NULL);
    snprintf(said, sizeof said, "{\"name\":\"Spark\",\"kind\":\"placement\",\"size\":%u,\"local\":-1,\"of\":%d", (unsigned)sizeof(Spark),
             (int)spark);
    PURR_CHECK(strstr(schema, said) != NULL);

    press(e, 18); // s
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(u32_at(p, 36) == 2u); // None shown: Main's scene and the counter alone

    // Shown by Spark: the spark (its child has none), after the match's entities, its key the local world's
    uint64_t bits[4] = {0}, local[4] = {0};
    want(bits, spark);
    want(bits, mark);
    want(bits, counter);
    want(local, spark);
    purr_embed_view_want(e, bits, types, local, NULL, 0);
    PURR_CHECK(purr_embed_view_again(e)); // The same frame's packet, with it
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 3u);
    uint64_t key[2], child[2], match_key[2];
    uint32_t flags = 0, parent = 0;
    entity_of(p, 2u, key, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && key[0] == 0u && key[1] != 0u && parent == PURR_PACKET_NONE);
    const uint8_t *rows = NULL;
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u && u32_at(rows, 0) == 2u);
    Spark read;
    memcpy(&read, values, sizeof read);
    uint32_t length = 0;
    const uint8_t *marks = strings_entry(p, size, read.marks.at, &length);
    int32_t two[2] = {0, 0};
    PURR_REQUIRE(marks != NULL && length == sizeof two);
    memcpy(two, marks, sizeof two);
    PURR_CHECK(read.heat == 2.0f && packet_text(p, size, read.name.at, "spark") && two[0] == 1 && two[1] == 2);
    PURR_CHECK(read.copied == 7); // Sparking: "spark" and two marks
    values = section(p, size, PURR_PACKET_COMPONENT, mark, &count, &rows); // The match's row, then the spark's
    PURR_REQUIRE(values != NULL && count == 2u);
    Mark marked[2];
    memcpy(marked, values, sizeof marked);
    PURR_CHECK(u32_at(rows, 0) < 2u && marked[0].at == 1 && u32_at(rows, 4) == 2u && marked[1].at == 9);
    entity_of(p, u32_at(rows, 0), match_key, &flags, &parent);
    PURR_CHECK(flags == 3u); // The counter, this machine's player's

    // Shown by Mark too: the child, its parent the spark's place
    want(local, mark);
    purr_embed_view_want(e, bits, types, local, NULL, 0);
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 4u);
    entity_of(p, 3u, child, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && parent == 2u && child[1] != key[1]);
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, mark, &count, NULL) != NULL && count == 3u);

    // Written whole by its own type: text and a list from what follows it; the packet written again has it, and the
    // next frame's views see it
    given_value g = {0};
    Spark s;
    memset(&s, 0, sizeof s);
    s.heat = 5.0f;
    s.name.at = given_text(&g, "lit");
    const int32_t seven = 7;
    s.marks.at = given_entry(&g, &seven, sizeof seven);
    static uint8_t bytes[4096];
    uint32_t n = given_bytes(&g, &s, sizeof s, bytes);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, n));
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.heat == 5.0f && packet_text(p, size, read.name.at, "lit") && read.copied == 0); // As written, whole
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.copied == 4); // "lit" and one mark

    // The child's Mark, whole: a component the match's entities have too is written on a local entity alone
    Mark m = {.at = 42};
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)mark, match_key[0], match_key[1], &m, sizeof m)); // The match's
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)mark, child[0], child[1], &m, sizeof m));

    // Refused, each leaving it: no entity, one that isn't there, the match's, too few bytes, text that isn't UTF-8,
    // a handle past what follows, the placement's own type
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, 0, 0, bytes, n));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, 0, 999999u, bytes, n));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, match_key[0], match_key[1], bytes, n));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, (uint32_t)sizeof s - 1u));
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)placed, key[0], key[1], bytes, n));
    given_value bad = {0};
    Spark refused = s;
    refused.heat = 9.0f;
    refused.name.at = given_text(&bad, "\xFF\xFE");
    refused.marks.at = 0;
    n = given_bytes(&bad, &refused, sizeof refused, bytes);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, n));
    refused.name.at = 5u;
    n = given_bytes(&bad, &refused, sizeof refused, bytes);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, n));

    // The spark is as it was written, and the child's Mark as it was written too
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.heat == 5.0f && packet_text(p, size, read.name.at, "lit"));
    values = section(p, size, PURR_PACKET_COMPONENT, mark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 3u);
    memcpy(marked, values, sizeof marked);
    PURR_CHECK(marked[0].at == 1); // The match's, as it was
    bool child_written = false;
    for (uint32_t i = 0; i < count; i++) {
        Mark one;
        memcpy(&one, values + i * sizeof one, sizeof one);
        child_written |= u32_at(rows, i * 4u) == 3u && one.at == 42;
    }
    PURR_CHECK(child_written);
    PURR_CHECK(purr_game_api.hash == hash);

    // D puts it out, its child with it: neither is in the next packet, and a write to it is refused
    press(e, 3); // d
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(u32_at(p, 36) == 2u);
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, spark, &count, NULL) != NULL && count == 0u);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)mark, child[0], child[1], &m, sizeof m));

    // Outside a match: L leaves it, and S lights another, shown as before
    press(e, 11); // l
    press(e, 18);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK((u32_at(p, 20) & 1u) == 0u && u32_at(p, 36) == 2u);
    entity_of(p, 0u, key, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY);
    values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u && u32_at(rows, 0) == 0u);
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.heat == 2.0f && packet_text(p, size, read.name.at, "spark"));
    s.heat = 6.0f;
    g = (given_value){0};
    s.name.at = given_text(&g, "out");
    s.marks.at = 0;
    n = given_bytes(&g, &s, sizeof s, bytes);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, n));
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    values = section(p, size, PURR_PACKET_COMPONENT, spark, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    memcpy(&read, values, sizeof read);
    PURR_CHECK(read.heat == 6.0f && packet_text(p, size, read.name.at, "out") && read.copied == 3);
    purr_embed_destroy(e);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)spark, key[0], key[1], bytes, n)); // No embed
}

// A tick time travel shows again runs its views on a local state of its own, whose local entities are its own: the
// packet carries those (none, as nothing lit one there), a write to the match's frames' spark is refused rather than
// landing on another entity of the same handle, and going on shows the spark as it was.
PURR_TEST(embed_shown_ticks_have_their_own_local_entities)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, 20, NULL);
    const int32_t spark = type_named("Spark");
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(spark >= 0 && types <= 256u);
    uint64_t bits[4] = {0}, local[4] = {0};
    want(bits, spark);
    want(local, spark);
    purr_embed_view_want(e, bits, types, local, NULL, 0);
    press(e, 18); // s
    frames(e, 20, NULL);
    uint32_t size = 0, count = 0, flags = 0, parent = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 3u);
    uint64_t key[2];
    entity_of(p, 2u, key, &flags, &parent);
    PURR_REQUIRE(flags == PURR_PACKET_LOCAL_ENTITY);
    Mark m = {.at = 8};
    purr_embed_travel travel;
    purr_embed_travel_of(e, &travel);
    PURR_REQUIRE(travel.state == PURR_TRAVEL_LIVE && travel.last > travel.first + 4u);
    PURR_REQUIRE(purr_embed_pause(e, true));
    PURR_REQUIRE(purr_embed_show(e, travel.last - 3u));
    frames(e, 1, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(u32_at(p, 36) == 2u); // The shown tick's local state lit none
    PURR_CHECK(section(p, size, PURR_PACKET_COMPONENT, spark, &count, NULL) != NULL && count == 0u);
    PURR_CHECK(!purr_embed_local_value(e, (uint32_t)type_named("Mark"), key[0], key[1], &m, sizeof m));
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 2, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 3u);
    uint64_t again[2];
    entity_of(p, 2u, again, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && again[0] == key[0] && again[1] == key[1]);
    PURR_CHECK(purr_embed_local_value(e, (uint32_t)type_named("Mark"), key[0], key[1], &m, sizeof m)); // The match's frames' again
    // A recording carried over by name to a build laid out as this one is (its layout's hash flipped): a layout whose
    // components local entities have too names each twice (Mark, and its local placement), and the match's world
    // takes the match's
    uint32_t recorded = 0;
    const uint8_t *saved = purr_embed_recording(e, &recorded);
    PURR_REQUIRE(saved != NULL && recorded > 16u);
    uint8_t *copy = malloc(recorded);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, recorded);
    copy[8 + 4] ^= 1u;
    PURR_CHECK(purr_embed_replay(e, copy, recorded));
    purr_embed_travel_of(e, &travel);
    PURR_CHECK(travel.refused[0] == '\0');
    if (travel.refused[0]) printf("    %s\n", travel.refused);
    purr_embed_replay_end(e);
    free(copy);
    purr_embed_destroy(e);
}

// A tick time travel shows again has the other program's objects the match's frames have (give_again): its local
// state is given them as it's made, one given while it shows reaches it too, and going on shows the match's frames'
// as they were.
PURR_TEST(embed_shown_ticks_hold_the_objects_given)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 10.0f);
    frames(e, 10, NULL);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *rows = NULL;
    PURR_REQUIRE(p && section(p, size, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows) && count == 1u);
    uint64_t key[2];
    memcpy(key, p + PURR_PACKET_HEADER + u32_at(rows, 0) * PURR_PACKET_ENTITY, sizeof key);
    const int32_t locals = type_named("Counter local");
    const uint32_t shape = local_field(locals, "shape"), look = local_field(locals, "look"), ding = local_field(locals, "ding");
    PURR_REQUIRE(locals >= 0 && shape != UINT32_MAX && look != UINT32_MAX && ding != UINT32_MAX);
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, shape, key[0], key[1], 11));
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, look, key[0], key[1], 12));
    frames(e, 20, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 12u && held_ding.id == 0u);

    purr_embed_travel travel;
    purr_embed_travel_of(e, &travel);
    PURR_REQUIRE(travel.state == PURR_TRAVEL_LIVE && travel.last > travel.first + 4u);
    PURR_REQUIRE(purr_embed_pause(e, true));
    PURR_REQUIRE(purr_embed_show(e, travel.last - 3u));
    held_shape = held_look = held_ding = (purr_external_ref){0};
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 12u && held_ding.id == 0u); // Given as the shown tick's state is made
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, ding, key[0], key[1], 13));
    PURR_CHECK(purr_embed_local_object(e, (uint32_t)locals, look, key[0], key[1], 0));
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 0u && held_ding.id == 13u); // ...and as more is given
    PURR_REQUIRE(purr_embed_show(e, travel.last - 1u));
    frames(e, 1, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 0u && held_ding.id == 13u); // Another tick shown: the same

    PURR_REQUIRE(purr_embed_pause(e, false));
    held_shape = held_look = held_ding = (purr_external_ref){0};
    frames(e, 2, NULL);
    PURR_CHECK(held_shape.id == 11u && held_look.id == 0u && held_ding.id == 13u); // The match's frames', given the same
    purr_embed_destroy(e);
}

// The prefab the packet's entity `place` says it's the root of (UINT32_MAX: none)
static uint32_t prefab_at(const uint8_t *p, const uint32_t place)
{
    return u32_at(p, PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY + 20u);
}

// Local entities of a prefab (P loads embed.tprefab's Lamp and spawns another, Lamping), which the other program shows
// by the prefab (purr_embed_view_want's `prefabs`, by its number among the schema's): their roots, each saying the
// prefab, after the match's entities; a child shown by a component of its own says none, its parent the root's place;
// no prefab bit, or a count that leaves it out, shows none; an unloaded one goes; a hundred spawned and put out at once,
// twice, leave the one still there saying its prefab. The match's own state is as it was.
PURR_TEST(embed_local_prefabs_are_shown_by_name)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 10, NULL);
    const int32_t flame = type_named("Flame");
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(flame >= 0 && types <= 256u);
    const uint64_t hash = purr_game_api.hash;
    uint32_t size = 0, count = 0, flags = 0, parent = 0;
    const char *schema = purr_embed_schema(e, &size);
    PURR_REQUIRE(schema != NULL);
    PURR_CHECK(strstr(schema, "\"prefabs\":[\"Lamp\"]") != NULL); // Lamp is prefab 0
    // A local singleton's declared defaults, which another program's component of it is authored from
    char said[128];
    snprintf(said, sizeof said, "{\"name\":\"Desk\",\"kind\":\"struct\",\"size\":%u,\"local\":-1,\"defaults\":\"", (unsigned)sizeof(Desk));
    PURR_CHECK(strstr(schema, said) != NULL);

    press(e, 15); // p
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL);
    PURR_CHECK(u32_at(p, 36) == 2u); // None shown: Main's scene and the counter

    uint64_t bits[4] = {0}, local[4] = {0}, prefabs[1] = {1u};
    want(bits, flame);
    purr_embed_view_want(e, bits, types, NULL, prefabs, 1u);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 4u);
    uint64_t first[2], second[2];
    entity_of(p, 2u, first, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && parent == PURR_PACKET_NONE && prefab_at(p, 2u) == 0u);
    entity_of(p, 3u, second, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && parent == PURR_PACKET_NONE && prefab_at(p, 3u) == 0u);
    PURR_CHECK(first[1] != second[1]);
    PURR_CHECK(prefab_at(p, 0u) == PURR_PACKET_NONE && prefab_at(p, 1u) == PURR_PACKET_NONE); // The match's say none
    const uint8_t *rows = NULL;
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, flame, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 2u);
    Flame levels[2];
    memcpy(levels, values, sizeof levels);
    PURR_CHECK(u32_at(rows, 0) >= 2u && u32_at(rows, 4) >= 2u && levels[0].level + levels[1].level == 11); // 4, and 7 spawned

    // Their wicks too, by a component of their own: no prefab, their parents the roots
    want(local, flame);
    purr_embed_view_want(e, bits, types, local, prefabs, 1u);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 6u);
    uint32_t roots = 0, wicks = 0;
    for (uint32_t k = 2; k < 6u; k++) {
        uint64_t key[2];
        entity_of(p, k, key, &flags, &parent);
        if (prefab_at(p, k) == 0u && parent == PURR_PACKET_NONE) roots++;
        if (prefab_at(p, k) == PURR_PACKET_NONE && parent >= 2u && parent < 6u && prefab_at(p, parent) == 0u) wicks++;
    }
    PURR_CHECK(roots == 2u && wicks == 2u);

    // No prefab bit, or a count short of it: none by their prefab
    purr_embed_view_want(e, bits, types, NULL, prefabs, 0u);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_CHECK(p != NULL && u32_at(p, 36) == 2u);
    purr_embed_view_want(e, bits, types, NULL, NULL, 1u);
    PURR_CHECK(purr_embed_view_again(e));
    p = purr_embed_view(e, &size);
    PURR_CHECK(p != NULL && u32_at(p, 36) == 2u);

    // U unloads the loaded one: the spawned one's left
    purr_embed_view_want(e, bits, types, NULL, prefabs, 1u);
    press(e, 20); // u
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 3u);
    values = section(p, size, PURR_PACKET_COMPONENT, flame, &count, &rows);
    PURR_REQUIRE(values != NULL && count == 1u);
    memcpy(levels, values, sizeof levels[0]);
    PURR_CHECK(levels[0].level == 7 && prefab_at(p, 2u) == 0u);

    // A hundred at once, put out the next frame, twice: what's kept of them goes, and the one left still says its prefab
    press(e, 10); // k
    press(e, 10);
    frames(e, 2, NULL);
    p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 3u);
    PURR_CHECK(prefab_at(p, 2u) == 0u);
    PURR_CHECK(purr_game_api.hash == hash);
    purr_embed_destroy(e);
}

PURR_TEST(embed_refuses_invalid_join_conditions_without_exiting)
{
    char delay[] = "--latency", jitter[] = "--jitter", loss[] = "--loss";
    char negative[] = "-1", large[] = "10001", nan_value[] = "nan", percent[] = "101";
    char *args[] = {delay, jitter, loss, loss, delay};
    char *values[] = {negative, large, nan_value, percent, NULL};
    for (int i = 0; i < 5; i++) {
        char *argv[] = {program, (char *)"--start", args[i], values[i]};
        purr_embed *e = start(values[i] ? 4 : 3, argv);
        PURR_REQUIRE(e != NULL);
        PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, i == 2 || i == 3 ? "ignored; it takes a percentage"
                                                                 : "ignored; it takes milliseconds"));
        purr_embed_destroy(e);
    }
}

// What the game logs and what the host can't do are the other program's to show: Debug.Log as it's said, a bad
// argument and a folder with no build as problems, asked for with or without an embed, each once.
PURR_TEST(embed_log_is_the_other_programs)
{
    heard(); // What the tests before this said
    char seed[] = "--seed", bad[] = "many";
    char *argv[] = {program, seed, bad, (char *)"--start"};
    purr_embed *e = start(4, argv);
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, "--seed ignored; it takes a whole number"));
    frames(e, 5, NULL);
    const Bump value = {.by = 7};
    PURR_CHECK(purr_embed_command(e, purr_game_layout.type_count, 0, 0, &value, sizeof value));
    frames(e, 10, NULL);
    PURR_CHECK(said_at(PURR_EMBED_LOG_GAME, PURR_EMBED_LINE, "bumped by 7", "embed.purr", 177)); // With where embed.purr says it
    PURR_CHECK(!purr_embed_log_next(e, &(purr_embed_said){0})); // Said once
    frames(e, 3, NULL);
    PURR_CHECK(!said(PURR_EMBED_LOG_GAME, "bumped by 7"));
    // An untested use that misses (embed.purr's Miss, from 11 bumps on): an error with its place, once
    const Bump more = {.by = 4};
    PURR_CHECK(purr_embed_command(e, purr_game_layout.type_count, 0, 0, &more, sizeof more));
    frames(e, 10, NULL);
    PURR_CHECK(said_at(PURR_EMBED_LOG_GAME_ERROR, PURR_EMBED_ERROR, "nobody names no Counter", "embed.purr", 373));
    frames(e, 5, NULL);
    PURR_CHECK(!said(PURR_EMBED_LOG_GAME_ERROR, "nobody names no Counter"));
    purr_embed_destroy(e);
#if !defined(__wasm__)
    // No embed, and why not: a folder purr built nothing in, and what makes a build: purr's own command, or the other
    // program's way where it says one (Godot's addon told its users to "make one with purr unity")
    PURR_CHECK(purr_embed_create(&(purr_embed_desc){.library_dir = "no-such-folder-of-builds", .argc = 1, .argv = argv}) == NULL);
    PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, "no build of the game in no-such-folder-of-builds yet; make one with purr unity"));
    PURR_CHECK(purr_embed_create(&(purr_embed_desc){.library_dir = "no-such-folder-of-builds", .argc = 1, .argv = argv,
                                                    .build_hint = "press Play"}) == NULL);
    PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, "no build of the game in no-such-folder-of-builds yet; press Play"));
    PURR_CHECK(purr_embed_create(&(purr_embed_desc){.argc = 1, .argv = argv}) == NULL);
    PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, "there's no game to start"));
    PURR_CHECK(purr_embed_create(NULL) == NULL);
    PURR_CHECK(said(PURR_EMBED_LOG_PROBLEM, "there's no game to start"));
#endif
}

// One game at a time. A second is refused with what to do, as an error of the program's (Unity's Console had only "the
// game didn't start. See the errors above", with none above it): the first goes on, and once it ends another starts
PURR_TEST(embed_says_why_a_second_game_is_refused)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 5, NULL);
    const int ticks = seen_ticks;
    (void)purr_embed_problems(e); // What was said before
    PURR_CHECK(purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv}) == NULL);
#if !defined(__wasm__) // (A page's console has it)
    const char *why = purr_embed_problems(NULL);
    PURR_CHECK(strstr(why, "already runs a game") != NULL);
    PURR_CHECK(strstr(why, "restart this program") != NULL);
#endif
    frames(e, 5, NULL);
    PURR_CHECK(seen_ticks > ticks);
    purr_embed_destroy(e);
    e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    PURR_CHECK(strcmp(purr_embed_problems(e), "") == 0);
    purr_embed_destroy(e);
}

// Main's match held for an opening (purr_embed_desc.start_held): the commands given it run as it starts, before Main's
// EarlySpawned handlers, once each; it starts with the first frame; and with nothing held, nothing is taken. Each
// start of Main the machine makes of its own is held so (the other program's request, the game's Session.Start()),
// and purr_embed_status.start_held says so; one in a scene named isn't. purr_embed_status.match is another for each
// match started, and the same from frame to frame of one.
// What the match said to the supplied network since the last call: how many packets, the last one's bytes in `last`
static uint32_t said_to_relay(purr_embed *e, uint8_t last[64], uint32_t *last_size)
{
    uint32_t size = 0, count = 0;
    const uint8_t *records = purr_embed_network_out(e, &size);
    for (uint32_t at = 0, n; at + 8u <= size; at += 8u + ((n + 3u) & ~3u)) {
        memcpy(&n, records + at + 4u, sizeof n);
        *last_size = n;
        memcpy(last, records + at + 8u, n < 64u ? n : 64u);
        count++;
    }
    return count;
}

// A room that a supplied consensus network opens (--opens) has this machine's opening, sent right behind the
// simulation's ID; one it joins says nothing of one
PURR_TEST(embed_opening_of_a_room_a_supplied_network_opens)
{
    char *argv[] = {program, "--network", "1200", "--consensus", "--opens", "--join", "room"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 7, .argv = argv, .start_held = true});
    PURR_REQUIRE(e != NULL);
    purr_embed_status status;
    purr_embed_network state;
    purr_embed_status_of(e, &status);
    purr_embed_network_of(e, &state);
    PURR_CHECK(status.start_held == 1u && state.ask == PURR_EMBED_NETWORK_IDLE);
    const uint32_t bump = purr_game_layout.type_count;
    const Bump value = {.by = 5};
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    frames(e, 1, NULL);
    purr_embed_status_of(e, &status);
    purr_embed_network_of(e, &state);
    PURR_CHECK(!status.start_held && status.state == PURR_SESSION_CONNECTING);
    PURR_CHECK(state.ask == PURR_EMBED_NETWORK_JOIN && strcmp(state.text, "room") == 0);
    uint8_t last[64];
    uint32_t n = 0;
    PURR_CHECK(said_to_relay(e, last, &n) == 2u);
    PURR_CHECK(n > 7u && last[0] == 0x11u && last[1] == 1u && !last[2] && last[5] == 0xffu && last[6] == 0xffu);
    // The next, in the same game: one it joins, then one it opens as the other program asks
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_JOIN, "other", 0));
    purr_embed_status_of(e, &status);
    PURR_CHECK(!status.start_held);
    said_to_relay(e, last, &n);
    frames(e, 1, NULL);
    PURR_CHECK(said_to_relay(e, last, &n) == 1u && n == 33u && last[0] == 0x01u);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_JOIN, "third", 1));
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.start_held == 1u);
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    said_to_relay(e, last, &n);
    frames(e, 1, NULL);
    PURR_CHECK(said_to_relay(e, last, &n) == 3u && last[0] == 0x11u && last[1] == 2u);
    purr_embed_destroy(e);
}

// What a start was given to open with goes to a dedicated server, and the start with it: this machine is in no match
PURR_TEST(embed_opening_is_taken_for_a_server)
{
    char *argv[] = {program};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 1, .argv = argv, .start_held = true});
    PURR_REQUIRE(e != NULL);
    uint8_t opens[512];
    PURR_CHECK(purr_embed_opening_take(e, opens, sizeof opens) == 0u); // None is held
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
    const uint32_t bump = purr_game_layout.type_count;
    const Bump value = {.by = 5};
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    purr_embed_status status;
    const uint32_t bytes = purr_embed_opening_take(e, opens, 3u); // No room for them: still held
    purr_embed_status_of(e, &status);
    PURR_CHECK(bytes > 4u && status.start_held == 1u);
    PURR_CHECK(purr_embed_opening_take(e, opens, sizeof opens) == bytes);
    PURR_CHECK(bytes % 2u == 0u && opens[0] + 2u == bytes / 2u && memcmp(opens, opens + bytes / 2u, bytes / 2u) == 0); // Each after its size
    frames(e, 10, NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(!status.start_held && !status.server && status.state == PURR_SESSION_OFFLINE && !status.disconnects);
    PURR_CHECK(purr_embed_opening_take(e, opens, sizeof opens) == 0u);
    purr_embed_destroy(e);
}

PURR_TEST(embed_opening_comes_before_main)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv, .start_held = true});
    PURR_REQUIRE(e != NULL);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(!status.server); // Held, till the first frame
    const uint32_t bump = purr_game_layout.type_count; // The game's first command
    const Bump value = {.by = 5};
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    PURR_CHECK(purr_embed_opening(e, bump, &value, sizeof value));
    PURR_CHECK(!purr_embed_opening(e, bump, &value, sizeof value - 1u)); // Not its size
    PURR_CHECK(!purr_embed_opening(e, bump + 1u, &value, sizeof value)); // Rename holds text: no opening takes it
    frames(e, 10, NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    const uint16_t first = status.match;
    frames(e, 1, NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.match == first); // One match's frames
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *opened = section(p, size, PURR_PACKET_SINGLETON, type_named("Opened"), &count, NULL);
    const uint8_t *tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(opened != NULL && tally != NULL);
    int32_t before = 0, bumps = 0;
    memcpy(&before, opened + offsetof(Opened, bumps), sizeof before);
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(before == 10); // Both, before Main's EarlySpawned handler ran
    PURR_CHECK(bumps == 10);  // ...and not again in a tick
    PURR_CHECK(!purr_embed_opening(e, bump, &value, sizeof value)); // Started: nothing held now
    PURR_CHECK(!status.start_held);
    // Every start of Main this machine makes of its own is held so: the other program's, after leaving...
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0));
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.start_held);
    PURR_CHECK(purr_embed_opening(e, bump, &(Bump){.by = 3}, sizeof value));
    frames(e, 10, NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.server && !status.start_held);
    PURR_CHECK(status.match != first); // Another match
    const uint16_t second = status.match;
    p = purr_embed_view(e, &size);
    opened = section(p, size, PURR_PACKET_SINGLETON, type_named("Opened"), &count, NULL);
    tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(opened != NULL && tally != NULL);
    memcpy(&before, opened + offsetof(Opened, bumps), sizeof before);
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(before == 3 && bumps == 3); // A new match's, opened before Main
    // ...and the game's own Session.Start() (R), which waits a frame for it, the match it replaces going on till then
    purr_embed_input input;
    memset(&input, 0, sizeof input);
    hold_key(&input, 17, true); // r
    frames(e, 1, &input);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.start_held);
    PURR_CHECK(purr_embed_opening(e, bump, &(Bump){.by = 4}, sizeof value));
    PURR_CHECK(purr_embed_opening(e, bump, &(Bump){.by = 4}, sizeof value));
    hold_key(&input, 17, false);
    frames(e, 10, &input);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && !status.start_held);
    PURR_CHECK(status.match != second && status.match != first);
    p = purr_embed_view(e, &size);
    opened = section(p, size, PURR_PACKET_SINGLETON, type_named("Opened"), &count, NULL);
    tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(opened != NULL && tally != NULL);
    memcpy(&before, opened + offsetof(Opened, bumps), sizeof before);
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(before == 8 && bumps == 8);
    // ...where one held and given nothing starts as it would have, with nothing before Main
    hold_key(&input, 17, true);
    frames(e, 1, &input);
    hold_key(&input, 17, false);
    frames(e, 10, &input);
    p = purr_embed_view(e, &size);
    tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(tally != NULL);
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(bumps == 0);
    // A start in a scene named isn't Main's: it isn't held, and takes nothing
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, "Arena", 0));
    purr_embed_status_of(e, &status);
    PURR_CHECK(!status.start_held);
    PURR_CHECK(!purr_embed_opening(e, bump, &value, sizeof value));
    heard(); // "bumped by ...", for each
    purr_embed_destroy(e);
    e = start(2, argv); // Not held: started as it's made, and nothing to open with
    PURR_REQUIRE(e != NULL);
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.server);
    PURR_CHECK(!purr_embed_opening(e, bump, &value, sizeof value));
    purr_embed_destroy(e);
}

// A burst past what the session holds at once (PURR_COMMAND_PENDING) waits its turn, in order: a level's objects placed
// in one frame all reach the match, whichever engine sent them
PURR_TEST(embed_burst_of_commands_all_arrive)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 5, NULL);
    const uint32_t bump = purr_game_layout.type_count;
    uint32_t size = 0, count = 0;
    heard();
    int32_t sum = 0;
    for (int32_t i = 1; i <= 300; i++) {
        const Bump by = {.by = i};
        sum += i;
        PURR_REQUIRE(purr_embed_command(e, bump, 0, 0, &by, sizeof by));
    }
    frames(e, 60, NULL);
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(tally != NULL);
    int32_t bumps;
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(bumps == sum);
    int32_t next = 1; // "bumped by ...", in the order they were sent
    for (purr_embed_said line; purr_embed_log_next(e, &line);) {
        const char *by = strstr(line.text, "bumped by ");
        if (by && atoi(by + 10) == next) next++;
    }
    PURR_CHECK(next == 301);
    purr_embed_destroy(e);
}

PURR_TEST(embed_full_channel_refuses_only_the_excess_commands)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 5, NULL);
    const uint32_t bump = purr_game_layout.type_count, rename = bump + 1u;
    const Bump one = {.by = 1}, extra = {.by = 100};
    const Rename empty = {0};
    uint32_t size = 0, count = 0;
    heard();
    for (uint32_t i = 0; i < PURR_COMMAND_QUEUED; i++)
        PURR_REQUIRE(purr_embed_command(e, bump, 0, 0, &one, sizeof one));
    PURR_CHECK(!purr_embed_command(e, bump, 0, 0, &extra, sizeof extra));
    PURR_CHECK(!purr_embed_command(e, rename, 0, 0, &empty, sizeof empty));
    PURR_CHECK(strncmp(purr_embed_refused(e), "too many commands are waiting", 29) == 0); // After the program's own name for the command
    PURR_CHECK(!purr_embed_log_next(e, &(purr_embed_said){0})); // The caller reports the refusal.
    frames(e, 10, NULL);
    PURR_CHECK(purr_embed_command(e, rename, 0, 0, &empty, sizeof empty));
    PURR_CHECK(purr_embed_command(e, bump, 0, 0, &extra, sizeof extra));
    frames(e, PURR_COMMAND_QUEUED / PURR_COMMANDS_PER_TICK * 2u + 10u, NULL);
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(tally != NULL);
    int32_t bumps;
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(bumps == (int32_t)PURR_COMMAND_QUEUED + extra.by);
    heard();
    purr_embed_destroy(e);
}

// A command from the other program reaches its handler as local code's would; a scene starts by its name.
PURR_TEST(embed_commands_and_scenes)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_CHECK(e != NULL);
    frames(e, 5, NULL);
    const uint32_t bump = purr_game_layout.type_count; // The first type after the layout's: the game's one command
    const Bump value = {.by = 7};
    PURR_CHECK(purr_embed_command(e, bump, 0, 0, &value, sizeof value));
    PURR_CHECK(!purr_embed_command(e, bump, 0, 0, &value, sizeof value - 1u)); // Not its size
    PURR_CHECK(!purr_embed_command(e, bump + 2u, 0, 0, &value, sizeof value)); // An event, no command
    frames(e, 10, NULL);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    const uint8_t *tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_CHECK(tally != NULL);
    int32_t bumps;
    memcpy(&bumps, tally + offsetof(Tally, bumps), sizeof bumps);
    PURR_CHECK(bumps == 7);
    // A command's text and list after its value: a count, the entries, their bytes
    const uint32_t rename = bump + 1u;
    uint8_t bytes[sizeof(Rename) + 4 + 24 + 4 + 3 + 12] = {0};
    Rename named = {0};
    named.name.at = 1;
    named.marks.at = 2;
    named.scores.at = 3; // A List<int>: its entry is its elements' bytes side by side, 4 each
    memcpy(bytes, &named, sizeof named);
    const uint8_t marks[3] = {7, 8, 9};
    const int32_t scores[3] = {-5, 70000, 3};
    const uint32_t tail[7] = {3, 0, 4, 4, sizeof marks, 4 + sizeof marks, sizeof scores};
    uint8_t *after = bytes + sizeof named + sizeof tail;
    memcpy(bytes + sizeof named, tail, sizeof tail);
    memcpy(after, "tidy", 4);
    memcpy(after + 4, marks, sizeof marks);
    memcpy(after + 4 + sizeof marks, scores, sizeof scores);
    const uint32_t whole = (uint32_t)(sizeof named + sizeof tail + 4 + sizeof marks + sizeof scores);
    PURR_CHECK(!purr_embed_command(e, rename, 0, 0, bytes, whole - 1u)); // The last list's bytes cut short
    uint32_t odd[7];
    memcpy(odd, tail, sizeof tail);
    odd[6] = sizeof scores - 1u; // Not a whole number of ints
    memcpy(bytes + sizeof named, odd, sizeof odd);
    PURR_CHECK(!purr_embed_command(e, rename, 0, 0, bytes, whole));
    memcpy(bytes + sizeof named, tail, sizeof tail);
    named.name.at = 4; // No such entry
    memcpy(bytes, &named, sizeof named);
    PURR_CHECK(!purr_embed_command(e, rename, 0, 0, bytes, whole));
    named.name.at = 1;
    memcpy(bytes, &named, sizeof named);
    after[0] = 0xFF; // Not UTF-8
    PURR_CHECK(!purr_embed_command(e, rename, 0, 0, bytes, whole));
    after[0] = 't';
    PURR_CHECK(purr_embed_command(e, rename, 0, 0, bytes, whole));
    frames(e, 10, NULL);
    p = purr_embed_view(e, &size);
    tally = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    PURR_REQUIRE(tally != NULL);
    Tally renamed;
    memcpy(&renamed, tally, sizeof renamed);
    uint32_t length = 0;
    const uint8_t *name = strings_entry(p, size, renamed.name.at, &length);
    PURR_CHECK(name && length == 4u && memcmp(name, "tidy", 4) == 0);
    const uint8_t *kept = strings_entry(p, size, renamed.marks.at, &length);
    PURR_CHECK(kept && length == sizeof marks && memcmp(kept, marks, sizeof marks) == 0);
    const uint8_t *scored = strings_entry(p, size, renamed.scores.at, &length);
    PURR_CHECK(scored && length == sizeof scores && memcmp(scored, scores, sizeof scores) == 0);
    PURR_CHECK(!purr_embed_request(e, PURR_REQUEST_START, "Nowhere", 0));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, "Arena", 0));
    frames(e, 10, NULL);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    purr_embed_destroy(e);
}

// Helper: packs a PuppetAim { mode, targets[3] } for purr_embed_local_field
static uint32_t pack_puppet_aim(uint8_t *buf, const int32_t mode, const int32_t t0, const int32_t t1, const int32_t t2)
{
    PuppetAim aim = {0};
    aim.mode = mode;
    aim.targets.at = 1;
    memcpy(buf, &aim, sizeof aim);
    const int32_t targets[3] = {t0, t1, t2};
    const uint32_t tail[3] = {1u, 0u, (uint32_t)sizeof targets};
    memcpy(buf + sizeof aim, tail, sizeof tail);
    memcpy(buf + sizeof aim + sizeof tail, targets, sizeof targets);
    return (uint32_t)(sizeof aim + sizeof tail + sizeof targets);
}

// Targeted late pass: purr_embed_local_field writes only one field without clobbering siblings,
// purr_embed_late_views(..., entities, count, false) runs per-entity [Embed] views only on those entities without
// rebuilding the frame's view packet, and purr_embed_read_local_field reads back plain values, strings and plain lists.
PURR_TEST(embed_targeted_late_views_and_local_field)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_START, "Puppets", 0));
    frames(e, 5, NULL);

    uint32_t psize = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &psize);
    PURR_REQUIRE(p != NULL && psize > PURR_PACKET_HEADER);
    const uint8_t *rows = NULL;
    const int32_t puppet_type = type_named("Puppet");
    const int32_t puppet_local = type_named("Puppet local");
    PURR_REQUIRE(puppet_type >= 0 && puppet_local >= 0);
    const uint8_t *values = section(p, psize, PURR_PACKET_COMPONENT, puppet_type, &count, &rows);
    PURR_REQUIRE(values != NULL && rows != NULL && count == 64u);

    // Map each puppet's id (0..63) to its entity handle
    purr_entity puppets[64];
    memset(puppets, 0, sizeof puppets);
    for (uint32_t i = 0; i < count; i++) {
        Puppet v;
        memcpy(&v, values + (size_t)i * sizeof v, sizeof v);
        PURR_REQUIRE(v.id >= 0 && v.id < 64);
        const uint32_t place = u32_at(rows, i * 4u);
        memcpy(&puppets[v.id], p + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY, sizeof(purr_entity));
    }

    // Snapshot the full view packet before the targeted late pass
    uint8_t *before = malloc(psize);
    PURR_REQUIRE(before != NULL);
    memcpy(before, p, psize);

    const uint32_t off_sibling = local_field(puppet_local, "sibling");
    const uint32_t off_tag = local_field(puppet_local, "tag");
    const uint32_t off_aim = local_field(puppet_local, "aim");
    const uint32_t off_pose = local_field(puppet_local, "pose");
    const uint32_t off_solved = local_field(puppet_local, "solved");
    PURR_REQUIRE(off_sibling != UINT32_MAX && off_tag != UINT32_MAX && off_aim != UINT32_MAX && off_pose != UINT32_MAX
                 && off_solved != UINT32_MAX);

    uint8_t aim_bytes[128];
    const uint32_t aim_size = pack_puppet_aim(aim_bytes, 10, 1000, 2000, 3000);

    // Bad arguments are rejected cleanly
    PURR_CHECK(!purr_embed_local_field(e, (uint32_t)puppet_local, 9999u, puppets[3].birth, puppets[3].lineage, aim_bytes, aim_size));
    PURR_CHECK(!purr_embed_local_field(e, (uint32_t)puppet_local, off_aim, 0, 0, aim_bytes, aim_size));
    PURR_CHECK(!purr_embed_local_field(e, (uint32_t)puppet_local, off_aim, puppets[3].birth, puppets[3].lineage, aim_bytes, 1u));
    PURR_CHECK(!purr_embed_local_field(e, (uint32_t)puppet_type, off_aim, puppets[3].birth, puppets[3].lineage, aim_bytes, aim_size));

    // Write only `aim` for puppets 3 and 17
    PURR_CHECK(purr_embed_local_field(e, (uint32_t)puppet_local, off_aim, puppets[3].birth, puppets[3].lineage, aim_bytes, aim_size));
    PURR_CHECK(purr_embed_local_field(e, (uint32_t)puppet_local, off_aim, puppets[17].birth, puppets[17].lineage, aim_bytes, aim_size));

    // Run [Embed] views ONLY on puppets 3 and 17, without rebuilding the view packet
    const purr_entity aimed[2] = {puppets[3], puppets[17]};
    PURR_CHECK(!purr_embed_late_views(e, NULL, 2u, false)); // NULL with non-zero count rejected
    PURR_CHECK(purr_embed_late_views(e, aimed, 2u, false));

    // The frame's view packet was not rebuilt
    uint32_t after_size = 0;
    const uint8_t *after = purr_embed_view(e, &after_size);
    PURR_CHECK(after == p && after_size == psize && memcmp(after, before, psize) == 0);
    free(before);

    // Read back only the posed bones and solved counters via purr_embed_read_local_field
    uint32_t rsize = 0;
    const uint8_t *pose3 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_pose, puppets[3].birth, puppets[3].lineage, &rsize);
    PURR_REQUIRE(pose3 != NULL && rsize == 60u * sizeof(int32_t));
    int32_t ints[60];
    memcpy(ints, pose3, sizeof ints);
    PURR_CHECK(ints[0] == 1010 && ints[1] == 2010 && ints[2] == 3010 && ints[3] == 303 && ints[59] == 359);

    const uint8_t *pose17 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_pose, puppets[17].birth, puppets[17].lineage, &rsize);
    PURR_REQUIRE(pose17 != NULL && rsize == 60u * sizeof(int32_t));
    memcpy(ints, pose17, sizeof ints);
    PURR_CHECK(ints[0] == 1010 && ints[1] == 2010 && ints[2] == 3010 && ints[3] == 1703 && ints[59] == 1759);

    // Targeted entities ran SolvePuppet once; untargeted entities did not run at all
    int32_t solved = -1;
    const uint8_t *s3 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_solved, puppets[3].birth, puppets[3].lineage, &rsize);
    PURR_REQUIRE(s3 != NULL && rsize == sizeof solved);
    memcpy(&solved, s3, sizeof solved);
    PURR_CHECK(solved == 1);

    const uint8_t *s0 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_solved, puppets[0].birth, puppets[0].lineage, &rsize);
    PURR_REQUIRE(s0 != NULL && rsize == sizeof solved);
    memcpy(&solved, s0, sizeof solved);
    PURR_CHECK(solved == 0);

    const uint8_t *s63 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_solved, puppets[63].birth, puppets[63].lineage, &rsize);
    PURR_REQUIRE(s63 != NULL && rsize == sizeof solved);
    memcpy(&solved, s63, sizeof solved);
    PURR_CHECK(solved == 0);

    // Sibling local fields (`sibling`, `tag`) were untouched by purr_embed_local_field
    int32_t sib = 0;
    const uint8_t *sib3 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_sibling, puppets[3].birth, puppets[3].lineage, &rsize);
    PURR_REQUIRE(sib3 != NULL && rsize == sizeof sib);
    memcpy(&sib, sib3, sizeof sib);
    PURR_CHECK(sib == 77);

    const uint8_t *tag3 = purr_embed_read_local_field(e, (uint32_t)puppet_local, off_tag, puppets[3].birth, puppets[3].lineage, &rsize);
    PURR_REQUIRE(tag3 != NULL && rsize == 4u && memcmp(tag3, "keep", 4) == 0);

    // Invalid reads return NULL
    PURR_CHECK(purr_embed_read_local_field(e, (uint32_t)puppet_local, 9999u, puppets[3].birth, puppets[3].lineage, &rsize) == NULL);
    PURR_CHECK(purr_embed_read_local_field(e, (uint32_t)puppet_local, off_pose, 123456789u, 987654321u, &rsize) == NULL);

    purr_embed_destroy(e);
}

// Measures targeted late pass (write only field + run on 8 aimed entities + read back 8 fields, no packet rebuild)
// against the old full-rebuild path (write whole local + run on all 64 entities + rebuild whole view packet).
PURR_TEST(embed_late_views_cost)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_START, "Puppets", 0));
    frames(e, 5, NULL);

    uint32_t psize = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &psize);
    const uint8_t *rows = NULL;
    const int32_t puppet_type = type_named("Puppet");
    const int32_t puppet_local = type_named("Puppet local");
    const uint8_t *values = section(p, psize, PURR_PACKET_COMPONENT, puppet_type, &count, &rows);
    PURR_REQUIRE(values != NULL && rows != NULL && count == 64u);

    purr_entity puppets[64];
    for (uint32_t i = 0; i < count; i++) {
        Puppet v;
        memcpy(&v, values + (size_t)i * sizeof v, sizeof v);
        const uint32_t place = u32_at(rows, i * 4u);
        memcpy(&puppets[v.id], p + PURR_PACKET_HEADER + (size_t)place * PURR_PACKET_ENTITY, sizeof(purr_entity));
    }

    const uint32_t off_aim = local_field(puppet_local, "aim");
    const uint32_t off_pose = local_field(puppet_local, "pose");
    uint8_t aim_bytes[128];
    const uint32_t aim_size = pack_puppet_aim(aim_bytes, 5, 10, 20, 30);

    // Whole local buffer for the old full-rebuild path (keeps sibling fields via PURR_EMBED_KEEP = 0xFFFFFFFF)
    uint8_t whole_bytes[256];
    Puppet_local pl;
    memset(&pl, 0, sizeof pl);
    pl.sibling = 77;
    pl.tag.at = 0xFFFFFFFFu;
    pl.pose.at = 0xFFFFFFFFu;
    pl.aim.mode = 5;
    pl.aim.targets.at = 1;
    memcpy(whole_bytes, &pl, sizeof pl);
    const int32_t targets[3] = {10, 20, 30};
    const uint32_t tail[3] = {1u, 0u, (uint32_t)sizeof targets};
    memcpy(whole_bytes + sizeof pl, tail, sizeof tail);
    memcpy(whole_bytes + sizeof pl + sizeof tail, targets, sizeof targets);
    const uint32_t whole_size = (uint32_t)(sizeof pl + sizeof tail + sizeof targets);

    double best_targeted = 1e30, best_rebuild = 1e30;
    const int reps = 50;
    for (int run = 0; run < 20; run++) {
        const double t0 = (double)purr_time_now_ns() * 1e-9;
        for (int r = 0; r < reps; r++) {
            for (int k = 0; k < 8; k++) {
                PURR_CHECK(purr_embed_local_field(e, (uint32_t)puppet_local, off_aim, puppets[k].birth, puppets[k].lineage, aim_bytes, aim_size));
            }
            PURR_CHECK(purr_embed_late_views(e, puppets, 8u, false));
            for (int k = 0; k < 8; k++) {
                uint32_t sz = 0;
                PURR_CHECK(purr_embed_read_local_field(e, (uint32_t)puppet_local, off_pose, puppets[k].birth, puppets[k].lineage, &sz) != NULL);
            }
        }
        const double dt = ((double)purr_time_now_ns() * 1e-9 - t0) / reps;
        if (dt < best_targeted) best_targeted = dt;

        const double t1 = (double)purr_time_now_ns() * 1e-9;
        for (int r = 0; r < reps; r++) {
            for (int k = 0; k < 8; k++) {
                PURR_CHECK(purr_embed_local_value(e, (uint32_t)puppet_local, puppets[k].birth, puppets[k].lineage, whole_bytes, whole_size));
            }
            PURR_CHECK(purr_embed_late_views(e, NULL, 0u, true));
        }
        const double dt1 = ((double)purr_time_now_ns() * 1e-9 - t1) / reps;
        if (dt1 < best_rebuild) best_rebuild = dt1;
    }
    printf("[measured] late views on 8 of 64 entities: targeted %.1f us vs full packet rebuild %.1f us (%.2fx faster)\n",
           best_targeted * 1e6, best_rebuild * 1e6, best_rebuild / best_targeted);
    PURR_CHECK(best_targeted > 0 && best_rebuild > 0);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// A debugger's view of the match and its changes to it (purr_embed_inspect, purr_embed_match_field)

// The counter's entity and value in packet `p`, false for none
static bool counter_in(const uint8_t *p, const uint32_t size, purr_entity *entity, Counter *value)
{
    uint32_t count = 0;
    const uint8_t *rows = NULL;
    const uint8_t *values = section(p, size, PURR_PACKET_COMPONENT, type_named("Counter"), &count, &rows);
    if (!values || count != 1u) return false;
    memcpy(entity, p + PURR_PACKET_HEADER + (size_t)u32_at(rows, 0) * PURR_PACKET_ENTITY, sizeof *entity);
    memcpy(value, values, sizeof *value);
    return true;
}

// The match's Tally in packet `p`, false for none
static bool tally_in(const uint8_t *p, const uint32_t size, Tally *value)
{
    uint32_t count = 0;
    const uint8_t *at = section(p, size, PURR_PACKET_SINGLETON, type_named("Tally"), &count, NULL);
    if (!at || count != 1u) return false;
    memcpy(value, at, sizeof *value);
    return true;
}

// The inspector's packet is the whole of what the frame showed, unblended: the singletons a narrowed want left out,
// this machine's local entities that nothing shows, the tick's own values; and it leaves the frame's packet, what's
// read and the events heard as they were: an event nothing reads isn't kept for its sake, and one that is, is in its
// frame's packet written again after it as before.
PURR_TEST(embed_inspect_is_the_whole_tick)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 20, NULL);
    press(e, 18); // s: a spark and its child, local entities
    const int32_t counter = type_named("Counter"), tally = type_named("Tally"), glance = type_named("Glance");
    const uint32_t ticked = purr_game_layout.type_count + 2u; // After the commands, Bump and Rename
    const uint32_t types = purr_game_layout.type_count + 3u;
    PURR_REQUIRE(counter >= 0 && tally >= 0 && glance >= 0 && types <= 256u);
    uint64_t bits[4] = {0};
    want(bits, counter);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    frames(e, 1, NULL);
    uint32_t size = 0, count = 0;
    const uint8_t *p = purr_embed_view(e, &size);
    PURR_REQUIRE(p != NULL && u32_at(p, 36) == 2u); // Main's scene and the counter: no local entity shown
    PURR_CHECK(!tally_in(p, size, &(Tally){0}));
    uint8_t *before = malloc(size);
    PURR_REQUIRE(before != NULL);
    memcpy(before, p, size);
    const uint32_t before_size = size;

    uint32_t whole = 0;
    const uint8_t *q = purr_embed_inspect(e, &whole);
    PURR_REQUIRE(q != NULL && whole >= PURR_PACKET_HEADER && u32_at(q, 16) == whole);
    PURR_CHECK(u32_at(q, 0) == PURR_PACKET_MAGIC && (u32_at(q, 20) & 1u) == 1u);
    float alpha;
    memcpy(&alpha, q + 32, sizeof alpha);
    PURR_CHECK(alpha == 1.0f);
    // Every entity: the match's two, then the spark and its child
    PURR_REQUIRE(u32_at(q, 36) == 4u);
    uint64_t key[2];
    uint32_t flags = 0, parent = 0;
    entity_of(q, 2u, key, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY);
    entity_of(q, 3u, key, &flags, &parent);
    PURR_CHECK(flags == PURR_PACKET_LOCAL_ENTITY && parent == 2u);
    PURR_CHECK(section(q, whole, PURR_PACKET_COMPONENT, type_named("Spark"), &count, NULL) != NULL && count == 1u);
    // What the want left out, the tick's own: Rise adds a tick's dt each tick, so the level is whole ticks' of it
    Tally t;
    PURR_REQUIRE(tally_in(q, whole, &t));
    const float ticks = t.level * 30.0f;
    PURR_CHECK(ticks >= 5.0f && ticks - (float)(int)(ticks + 0.5f) < 1e-3f && (float)(int)(ticks + 0.5f) - ticks < 1e-3f);
    PURR_CHECK(section(q, whole, PURR_PACKET_SINGLETON, glance, &count, NULL) != NULL);
    PURR_CHECK(section(q, whole, PURR_PACKET_SINGLETON, type_named("Shelf"), &count, NULL) != NULL);
    purr_entity entity;
    Counter c;
    PURR_REQUIRE(counter_in(q, whole, &entity, &c));
    PURR_CHECK(c.ticks == seen_ticks && packet_text(q, whole, c.label.at, "counted"));
    PURR_CHECK(section(q, whole, PURR_PACKET_EVENTS, 0, &count, NULL) == NULL);
    // The frame's packet is as it was
    p = purr_embed_view(e, &size);
    PURR_CHECK(p != NULL && size == before_size && memcmp(p, before, size) == 0);
    free(before);

    // An event nothing reads isn't kept because the inspector's packet reads everything
    uint32_t unheard = 0;
    for (int frame = 0; frame < 20; frame++) {
        frames(e, 1, NULL);
        PURR_REQUIRE(purr_embed_inspect(e, &whole) != NULL);
        frames(e, 1, NULL);
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        unheard += heard_of(p, size, ticked);
    }
    PURR_CHECK(unheard == 0u);
    // ...and one that's read is in its frame's packet written again after the inspector's, and never after
    want(bits, (int32_t)ticked);
    purr_embed_view_want(e, bits, types, NULL, NULL, 0);
    uint32_t heard = 0, kept = 0, later = 0;
    for (int frame = 0; frame < 40; frame++) {
        frames(e, 1, NULL);
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        const uint32_t now = heard_of(p, size, ticked);
        if (!now) continue;
        heard += now;
        q = purr_embed_inspect(e, &whole);
        PURR_REQUIRE(q != NULL);
        PURR_CHECK(heard_of(q, whole, ticked) == 0u);
        PURR_CHECK(purr_embed_view_again(e));
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        kept += heard_of(p, size, ticked);
        frames(e, 1, NULL);
        p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL);
        later += heard_of(p, size, ticked);
        frame++;
    }
    PURR_CHECK(heard >= 1u && kept == heard && later == 0u);

    // Outside a match: the local state alone
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    q = purr_embed_inspect(e, &whole);
    PURR_REQUIRE(q != NULL);
    PURR_CHECK((u32_at(q, 20) & 1u) == 0u && section(q, whole, PURR_PACKET_SINGLETON, glance, &count, NULL) != NULL);
    purr_embed_destroy(e);
    PURR_CHECK(purr_embed_inspect(e, &whole) == NULL && whole == 0u);
}

// A value for purr_embed_match_field: `value` (`size` bytes) and what `g` holds after it
static uint32_t field_bytes(const given_value *g, const void *value, const uint32_t size, uint8_t *out)
{
    return given_bytes(g, value, size, out);
}

// Writes the counter's ticks, rate, label and marks and Tally's bumps and name, as a debugger does
static void write_fields(purr_embed *e, const purr_entity counter, const int32_t ticks)
{
    static uint8_t bytes[1024];
    const uint32_t counter_type = (uint32_t)type_named("Counter"), tally_type = (uint32_t)type_named("Tally");
    PURR_CHECK(purr_embed_match_field(e, counter_type, offsetof(Counter, ticks), counter.birth, counter.lineage, &ticks,
                                      sizeof ticks));
    const float rate = 7.5f;
    PURR_CHECK(purr_embed_match_field(e, counter_type, offsetof(Counter, rate), counter.birth, counter.lineage, &rate,
                                      sizeof rate));
    given_value g = {0};
    purr_text label = {given_text(&g, "renamed")};
    uint32_t n = field_bytes(&g, &label, sizeof label, bytes);
    PURR_CHECK(purr_embed_match_field(e, counter_type, offsetof(Counter, label), counter.birth, counter.lineage, bytes, n));
    memset(&g, 0, sizeof g);
    const int32_t marks[2] = {11, 12};
    purr_list list = {given_entry(&g, marks, sizeof marks)};
    n = field_bytes(&g, &list, sizeof list, bytes);
    PURR_CHECK(purr_embed_match_field(e, counter_type, offsetof(Counter, marks), counter.birth, counter.lineage, bytes, n));
    const int32_t bumps = 42;
    PURR_CHECK(purr_embed_match_field(e, tally_type, offsetof(Tally, bumps), 0, 0, &bumps, sizeof bumps));
    memset(&g, 0, sizeof g);
    purr_text name = {given_text(&g, "tallied")};
    n = field_bytes(&g, &name, sizeof name, bytes);
    PURR_CHECK(purr_embed_match_field(e, tally_type, offsetof(Tally, name), 0, 0, bytes, n));
}

// Whether `p` has what write_fields wrote, the counter's ticks at least `ticks`
static bool fields_written(const uint8_t *p, const uint32_t size, const int32_t ticks)
{
    purr_entity entity;
    Counter c;
    Tally t;
    if (!counter_in(p, size, &entity, &c) || !tally_in(p, size, &t)) return false;
    uint32_t length = 0;
    const uint8_t *marks = strings_entry(p, size, c.marks.at, &length);
    int32_t mark[2] = {0, 0};
    if (marks && length == sizeof mark) memcpy(mark, marks, sizeof mark);
    return c.ticks >= ticks && c.ticks < ticks + 60 && c.rate == 7.5f && packet_text(p, size, c.label.at, "renamed")
        && mark[0] == 11 && mark[1] == 12 && t.bumps == 42 && packet_text(p, size, t.name.at, "tallied");
}

// The match's fields a debugger writes, an int, a float, text and a list of a component's and a singleton's, are the
// match's from the tick it's at on: the next ticks go on from them, its views see them, the session stays as it was
// (no resync), and the recording keeps the jump, so replaying it makes each tick's world again with the hash the
// match's had.
PURR_TEST(embed_match_fields_are_written)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    frames(e, 30, NULL);
    uint32_t size = 0;
    const uint8_t *q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    purr_entity counter;
    Counter c;
    PURR_REQUIRE(counter_in(q, size, &counter, &c));
    write_fields(e, counter, 1000);
    // Shown at once by no packet (the frame's worlds are gone), and by the next frame's
    q = purr_embed_inspect(e, &size);
    PURR_CHECK(q != NULL && (u32_at(q, 20) & 1u) == 0u);
    frames(e, 1, NULL);
    q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    PURR_CHECK(fields_written(q, size, 1000));
    frames(e, 30, NULL);
    q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    PURR_CHECK(fields_written(q, size, 1010));
    PURR_CHECK(seen_ticks >= 1010);
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0u && status.world_resends == 0u);
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    PURR_CHECK(t.state == PURR_TRAVEL_LIVE && t.last >= t.first + 25u); // A second of ticks, none let go

    // The recording, replayed: each tick made again from the jump, with the match's hashes
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    uint32_t recorded = 0;
    const uint8_t *saved = purr_embed_recording(e, &recorded);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(recorded);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, recorded);
    PURR_REQUIRE(purr_embed_replay(e, copy, recorded));
    purr_embed_travel_of(e, &t);
    for (uint32_t tick = t.first; tick <= t.last; tick++) PURR_REQUIRE(purr_embed_show(e, tick));
    purr_embed_travel_of(e, &t);
    PURR_CHECK(t.differs == 0u && t.unreadable == 0u && t.checked == t.last);
    // ...and no field is written while a recording shows, which a debugger is told before it asks
    PURR_CHECK(!strncmp(purr_embed_match_fixed(e), "a recording is showing", 22));
    const int32_t ticks = 5;
    PURR_CHECK(!purr_embed_match_field(e, (uint32_t)type_named("Counter"), offsetof(Counter, ticks), counter.birth,
                                       counter.lineage, &ticks, sizeof ticks));
    PURR_CHECK(!strcmp(purr_embed_refused(e), purr_embed_match_fixed(e)));
    purr_embed_replay_end(e);
    PURR_CHECK(purr_embed_match_fixed(e)[0] == '\0');
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0));
    frames(e, 1, NULL);
    PURR_CHECK(!strcmp(purr_embed_match_fixed(e), "this machine is in no match."));
    free(copy);
    purr_embed_destroy(e);
}

// Paused at an earlier tick, the write is that tick's: the ticks after it are let go, the match stays paused and
// shows it, and goes on from it once it's let go on
PURR_TEST(embed_match_fields_are_written_at_the_tick_shown)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    frames(e, 40, NULL);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1, NULL);
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    PURR_REQUIRE(t.last > t.first + 10u);
    const uint32_t back = t.last - 8u;
    PURR_REQUIRE(purr_embed_show(e, back));
    frames(e, 1, NULL);
    uint32_t size = 0;
    const uint8_t *q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL && u32_at(q, 24) == back); // The tick shown's
    purr_entity counter;
    Counter c;
    PURR_REQUIRE(counter_in(q, size, &counter, &c));
    const int32_t was = c.ticks;
    write_fields(e, counter, 500);
    purr_embed_travel_of(e, &t);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED && t.last == back && t.shown == back);
    frames(e, 3, NULL);
    purr_embed_travel_of(e, &t);
    PURR_CHECK(t.state == PURR_TRAVEL_PAUSED && t.last == back && t.shown == back);
    q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    PURR_CHECK(fields_written(q, size, 500));
    PURR_REQUIRE(counter_in(q, size, &counter, &c));
    PURR_CHECK(c.ticks == 500 && was != 500);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 10, NULL);
    q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    PURR_CHECK(fields_written(q, size, 501));
    purr_embed_destroy(e);
}

// What isn't a field of the match's, or isn't its value, is refused, with nothing changed
PURR_TEST(embed_match_fields_refused)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = start(2, argv);
    PURR_REQUIRE(e != NULL);
    frames(e, 30, NULL);
    uint32_t size = 0;
    const uint8_t *q = purr_embed_inspect(e, &size);
    PURR_REQUIRE(q != NULL);
    purr_entity counter;
    Counter c;
    PURR_REQUIRE(counter_in(q, size, &counter, &c));
    purr_entity scene; // Main's scene's entity, which has no counter
    memcpy(&scene, q + PURR_PACKET_HEADER + (memcmp(q + PURR_PACKET_HEADER, &counter, sizeof counter) == 0 ? PURR_PACKET_ENTITY : 0u),
           sizeof scene);
    PURR_REQUIRE(scene.birth != counter.birth || scene.lineage != counter.lineage);
    uint8_t *before = malloc(size);
    PURR_REQUIRE(before != NULL);
    memcpy(before, q, size);
    const uint32_t before_size = size;
    const uint32_t type = (uint32_t)type_named("Counter"), tally = (uint32_t)type_named("Tally");
    const int32_t ticks = 1000;
    const int64_t wide = 1000;
    const uint32_t local = (uint32_t)type_named("Counter local"), glance = (uint32_t)type_named("Glance");
    PURR_REQUIRE(type_named("Counter local") >= 0 && type_named("Glance") >= 0);
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks) + 1u, counter.birth, counter.lineage, &ticks, sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks), counter.birth, counter.lineage, &ticks, 2u));
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks), counter.birth, counter.lineage, &wide, sizeof wide));
    PURR_CHECK(!purr_embed_match_field(e, local, local_field((int32_t)local, "number"), counter.birth, counter.lineage, &ticks,
                                       sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, glance, offsetof(Glance, frames), 0, 0, &ticks, sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks), scene.birth, scene.lineage, &ticks, sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks), 0, 0, &ticks, sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, tally, offsetof(Tally, bumps), counter.birth, counter.lineage, &ticks, sizeof ticks));
    PURR_CHECK(!purr_embed_match_field(e, 100000u, 0, 0, 0, &ticks, sizeof ticks));
    // Text that isn't UTF-8, a handle past what follows, a list whose bytes aren't whole elements
    static uint8_t bytes[256];
    given_value g = {0};
    const uint8_t bad[2] = {0xC3, 0x28};
    purr_text text = {given_entry(&g, bad, sizeof bad)};
    uint32_t n = given_bytes(&g, &text, sizeof text, bytes);
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, label), counter.birth, counter.lineage, bytes, n));
    text.at = 7u;
    n = given_bytes(&g, &text, sizeof text, bytes);
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, label), counter.birth, counter.lineage, bytes, n));
    memset(&g, 0, sizeof g);
    const uint8_t odd[6] = {1, 2, 3, 4, 5, 6};
    purr_list list = {given_entry(&g, odd, sizeof odd)};
    n = given_bytes(&g, &list, sizeof list, bytes);
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, marks), counter.birth, counter.lineage, bytes, n));
    PURR_CHECK(!purr_embed_match_field(e, type, offsetof(Counter, ticks), counter.birth, counter.lineage, NULL, sizeof ticks));
    // Nothing changed: the frame's worlds are still there, and the same
    q = purr_embed_inspect(e, &size);
    PURR_CHECK(q != NULL && size == before_size && memcmp(q, before, size) == 0);
    free(before);
    purr_embed_destroy(e);
}
