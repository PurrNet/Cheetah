// A player in Consensus rooms of the embed's own (platform/src/consensus.c, purr/embed.h's --hosting), for
// consensus_rooms.mjs, which runs one a player beside a PurrLay of its own, a process each or a frame of a page's each.
//
//   purr_platform_consensus_rooms [purr/embed.h's arguments] -- <step>...
//
// It does the steps in order, each a frame's or waited for up to 20 seconds, and says what it saw. The first that
// doesn't come ends it with FAIL.

#if !defined(_WIN32) && !defined(__wasm__)
#define _DEFAULT_SOURCE // nanosleep and setenv under strict C
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Built as purr_platform_consensus_rebuild it has no game of its own: it loads purr's builds of one from the folder
// PURR_TEST_BUILDS, as an editor's embed does, and hears from their C (consensus_rebuild_library.c) through the environment
#ifndef CONSENSUS_REBUILD
#include "game.h"
#include "purr/run.h"
#endif
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "embed_told.h"
#include "purr/platform.h"
#include "consensus.h"
#include "purr/session.h"
#include "purr/time.h"

#if defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#endif
#include <time.h>

#define SPACE 36u // In purr_keyboard's order

static purr_embed *embed;
static int ticks, players, held, bumps, to_bump, level, began_in, placer, seen_in = -1;
static const char *starts_in, *rooms_in; // `starts` and `rooms`: the levels a match's start opens with, a digit each
static char **steps;
static int step_count, step;
static bool entered, holding, reloaded; // `reloaded`: other code of the game runs, as the log says
static double waited;
static double register_said = -1.0; // When the step `register` said the build, by `waited`
static double frame_takes;
static double tick_takes; // `busy`: how many ms each tick it runs takes
static double drums;      // `drums`: space goes down or up each time so many ms are over
static double drummed;
static uint32_t disconnects;
static uint32_t port;    // `port`: of a relay on this machine that wants no ticket, for a route with no balancer
static char route[512]; // `route`: what says where another program's rooms are, after the name (purr_embed_consensus_room)
static bool makes;      // ...and whether this machine opens the one it asked for
static uint32_t given;  // The asking that has its room
static float progress;  // As the last frame had the join's
static bool went_back;  // ...which only ever goes on, or is 0 again outside a match
static bool in_editor;  // `as:editor`: the program is an editor its game is made in, which changes the match (purr_embed_match_field)
static uint32_t voice;  // `talks`: the type of packet it says and hears, from that step on
static uint32_t said;
static int heard_said;
static int ran_ahead, ran_apart, ran_wrong; // Frames the runner the filter says no to was drawn behind the other, and ahead of it
static int there = -1; // How long Session.region is, as the game's view read it: below 0 with a library's (consensus_rebuild.mjs)

void Seen(const int t, const int p, const int h, const int b, const int l, const int began, const int who)
{
    placer = who;
    if (seen_in < 0) seen_in = l;
    level = l;
    began_in = began;
    ticks = t;
    players = p;
    held = h;
    bumps = b;
}

void There(const int region)
{
    there = region;
}

void Ran(const int ahead, const int left)
{
    ran_ahead = ahead;
    ran_apart += left < ahead;
    ran_wrong += left > ahead;
}

int Bumping(void)
{
    const int now = to_bump;
    to_bump = 0;
    return now;
}

#ifdef CONSENSUS_REBUILD
static void say(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

static void hear_library(void)
{
    const char *seen = getenv("PURR_TEST_SEEN");
    int v[7];
    if (seen && sscanf(seen, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7)
        Seen(v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
    if (Bumping()) say("PURR_TEST_BUMP", "1");
}
#endif

#ifdef CONSENSUS_REBUILD
// Where Tally has `field`, as this build of the game lays it out
static bool tally_at(const char *field, uint32_t *type, uint32_t *offset, uint32_t *size)
{
    char name[64];
    snprintf(name, sizeof name, "PURR_TEST_AT_%s", field);
    const char *at = getenv(name);
    return at && sscanf(at, "%u %u %u", type, offset, size) == 3;
}
#else
static bool tally_at(const char *field, uint32_t *type, uint32_t *offset, uint32_t *size)
{
    for (*type = 0; *type < purr_game_layout.type_count; ++*type) {
        const purr_layout_type *t = &purr_game_layout.types[*type];
        for (uint32_t i = 0; !strcmp(t->name, "Tally") && i < t->field_count; i++) {
            if (strcmp(t->fields[i].name, field)) continue;
            *offset = t->fields[i].offset;
            *size = t->fields[i].size;
            return true;
        }
    }
    return false;
}
#endif

static uint32_t word(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

// What a debugger beside the match shows of a field of Tally: its last number, as `marks` has many. -1 with none there
static int inspected(const char *field)
{
    uint32_t type, offset, bytes, size = 0;
    const uint8_t *p = purr_embed_inspect(embed, &size);
    if (!p || !tally_at(field, &type, &offset, &bytes)) return -1;
    uint32_t at = PURR_PACKET_HEADER + word(p, 36) * PURR_PACKET_ENTITY;
    for (uint32_t s = word(p, 40); s; s--) {
        at = (at + 7u) & ~7u;
        if (word(p, at) == PURR_PACKET_SINGLETON && word(p, at + 4u) == type)
            return (int)word(p, at + PURR_PACKET_SECTION + offset + bytes - 4u);
        at += PURR_PACKET_SECTION + word(p, at + 16u);
    }
    return -1;
}

#ifdef CONSENSUS_REBUILD
// What an editor beside a game does with a room's edits (purr/share.h), of builds that are all there: PURR_TEST_TOOL is its
// name, PURR_TEST_EDITS has each build under its simulation's identity, and in PURR_TEST_HELD the game finds what is put
// in, and the tool what its developer saved, `save-1` on, an identity each.
static char tool_runs[65];
static uint32_t tool_in, tool_saved;

static bool copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    char part[1100];
    snprintf(part, sizeof part, "%s.part", to);
    FILE *out = in ? fopen(part, "wb") : NULL;
    static char bytes[65536];
    for (size_t n; out && (n = fread(bytes, 1, sizeof bytes, in)) != 0;) fwrite(bytes, 1, n, out);
    if (in) fclose(in);
    return out && !fclose(out) && !rename(part, to);
}

static void build_path(char out[1024], const char *identity)
{
    snprintf(out, 1024, "%s/%.64s", getenv("PURR_TEST_EDITS"), identity);
}

static void tool_says(const char *format, const char *a, const char *b)
{
    char line[256];
    snprintf(line, sizeof line, format, a, b);
    if (!purr_embed_edits_take(embed, line)) printf("FAIL: the embed didn't take: %s\n", line);
}

static void tool_frame(void)
{
    const char *held = getenv("PURR_TEST_HELD"), *told;
    if (!held) return;
    char path[1024], file[1024];
    while ((told = purr_embed_edits_next(embed)) != NULL) {
        printf("tool: %.*s\n", 400, told);
        const char *text = strchr(told, '\t');
        const size_t kind = text ? (size_t)(text++ - told) : strlen(told);
        char id[65] = "";
        if (text) snprintf(id, sizeof id, "%.64s", text);
#define TOLD(what) (kind == sizeof what - 1u && memcmp(told, what, kind) == 0)
        if (TOLD("begin")) tool_says("share\t%s\t%s", getenv("PURR_TEST_TOOL"), getenv("PURR_TEST_ALWAYS") ? "1" : "0");
        if (TOLD("hold")) tool_says("from\t%s%s", held, "");
        if (TOLD("release")) tool_says("from\t%s%s", "", "");
        if (TOLD("hold") || TOLD("runs")) snprintf(tool_runs, sizeof tool_runs, "%s", id);
        if (TOLD("ask")) tool_says("say\taccept%s%s", "", "");
        if (TOLD("said") && text[0] == '0') printf("tool: not taken\n");
        if (TOLD("build") && text[65]) { // With no bytes it isn't this machine's to make
            build_path(path, id);
            FILE *there = fopen(path, "rb");
            if (there) fclose(there);
            tool_says(there ? "say\tready\t%s%s" : "say\tfailed\tno such build", id, "");
        }
        if (TOLD("swap")) {
            build_path(path, id);
            snprintf(file, sizeof file, "%s/game-%u%s", held, (unsigned)++tool_in, getenv("PURR_TEST_SUFFIX"));
            if (!copy_file(path, file)) printf("FAIL: %s can't be copied\n", path);
        }
#undef TOLD
    }
    snprintf(path, sizeof path, "%s/save-%u", held, (unsigned)tool_saved + 1u);
    FILE *saved = tool_runs[0] ? fopen(path, "rb") : NULL;
    if (!saved) return;
    char id[66] = "";
    const size_t n = fread(id, 1, 65, saved);
    fclose(saved);
    tool_saved++;
    // One that ends in a dot can't be sent. The bytes of the others are many, and nothing.
    static char offer[2u * 64u + 60000u];
    int at = snprintf(offer, sizeof offer, "say\toffer\t%.64s\t%s\t", id, tool_runs);
    for (int i = 0; n != 65u && i < 53336; i++) offer[at++] = 'A';
    offer[at] = '\0';
    if (!purr_embed_edits_take(embed, offer)) printf("tool: not taken\n");
}
#endif

// What became of the session, as the program hears it after each frame
static void say_told(void)
{
    char all[2048];
    snprintf(all, sizeof all, "%s", told(embed));
    bool some = false;
    for (char *line = strtok(all, "\n"); line; line = strtok(NULL, "\n"), some = true) printf("told: %s\n", line);
    if (some) printf("there: %s\n", told_players(embed));
}

static void say_log(void)
{
    for (purr_embed_said line; purr_embed_log_next(embed, &line);) {
        if (strstr(line.text, "purr: reloaded")) reloaded = true;
        printf("log: %s\n", line.text);
    }
}

// Whether the step is over: `began` as its first frame is, for what it does once
static bool over(const char *name, const char *value, const bool began, const purr_embed_status *s)
{
    if (strcmp(name, "open") == 0) return purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, PURR_PORT_UNSAID);
    if (strcmp(name, "open-as") == 0) { // A room of a code the game gives; what refuses it is said
        const bool asked = purr_embed_request(embed, PURR_REQUEST_OPEN, value, PURR_PORT_UNSAID);
        printf("asked %d: %s\n", asked, asked ? "" : purr_embed_refused(embed));
        return true;
    }
    if (strcmp(name, "openport") == 0) return purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, (uint32_t)atoi(value));
    if (strcmp(name, "join") == 0) return purr_embed_request(embed, PURR_REQUEST_JOIN, value, 0);
    // As Unity's NetworkManager has them (--network 1200 --consensus): `route:<balancer>|<key>|<region>|...`, and then a
    // room made or joined by its name
    if (strcmp(name, "route") == 0) {
        snprintf(route, sizeof route, "%s", value);
        for (char *c = route; *c; c++) *c = *c == '|' ? '\n' : *c;
        return true;
    }
    if (strcmp(name, "port") == 0) return (port = (uint32_t)atoi(value)) != 0u;
    if (strcmp(name, "makes") == 0 || strcmp(name, "enters") == 0) {
        makes = name[0] == 'm';
        return purr_embed_request(embed, PURR_REQUEST_JOIN, value, makes);
    }
    if (strcmp(name, "leave") == 0) {
        if (began) purr_embed_request(embed, PURR_REQUEST_LEAVE, NULL, 0);
        disconnects = s->disconnects; // Its own isn't one to report
        return s->state == PURR_SESSION_OFFLINE && !began;
    }
    if (strcmp(name, "stops") == 0) { // The program's own network is stopped, as a game stops Unity's NetworkManager
        purr_embed_network network;
        purr_embed_network_of(embed, &network);
        return purr_embed_network_failed(embed, network.serial, PURR_DISCONNECT_LEFT, "");
    }
    if (strcmp(name, "late") == 0) { // How it joins a match under way, as purr_embed_late_join takes it
        purr_embed_late_join(embed, atoi(value));
        return true;
    }
    if (strcmp(name, "progress") == 0) { // How far its join is, in percent
        if ((int)(s->join_progress * 100.0f) != atoi(value)) return false;
        printf("progress %s, %s\n", value, went_back ? "after it went back" : "never back");
        return true;
    }
    if (strcmp(name, "start") == 0) return purr_embed_request(embed, PURR_REQUEST_START, NULL, 0);
    if (strcmp(name, "registers") == 0) {
        purr_embed_consensus_registers(embed, true);
        return true;
    }
    if (strcmp(name, "checks") == 0) {
        purr_embed_authenticates(embed, PURR_EMBED_WHO_CHECKED);
        return true;
    }
    if (strcmp(name, "register") == 0) { // As an editor's request would, a moment on: the test's relay has the build by then
        uint8_t build[32];
        uint32_t most = 0;
        if (register_said >= 0.0) {
            if (waited - register_said < 0.3) return false;
            register_said = -1.0;
            purr_embed_consensus_registered(embed, value);
            return true;
        }
        if (!purr_embed_consensus_unregistered(embed, build, &most)) return false;
        printf("register ");
        for (int i = 0; i < 32; i++) printf("%02x", build[i]);
        printf(" for %u, solo %d\n", (unsigned)most, s->server);
        register_said = waited;
        return false;
    }
    if (strcmp(name, "opening") == 0) {
        if (s->consensus != 1u || !s->server || s->open || s->room[0]) return false;
        printf("opening, solo at %d\n", ticks);
        return true;
    }
    if (strcmp(name, "alone") == 0) return s->consensus == 1u && s->state == PURR_SESSION_OFFLINE; // Opening one from no match
    if (strcmp(name, "in") == 0) {
        if (s->state != PURR_SESSION_CONNECTED || s->consensus != 2u || !s->room[0] || (starts_in && !ticks)) return false;
        if (starts_in) printf("level %d, began in %d, first seen in %d\n", level, began_in, seen_in);
        if (starts_in && placer) printf("placed by %d\n", placer);
        printf("room %s player %u server %d ticks %d\n", s->room, (unsigned)s->player, s->server, ticks);
        return true;
    }
    if (strcmp(name, "region") == 0) { // Where its room is, for the program and for the game's own views
        if (strcmp(s->region, value) != 0) return false;
        if (there >= 0 && there != (int)strlen(value))
            printf("FAIL: the program has the region '%s', and the game's view one of %d letters\n", value, there);
        return true;
    }
    if (strcmp(name, "asks-host") == 0) { // What only a machine that runs a match can do, where none does
        const bool asked = purr_embed_request(embed, PURR_REQUEST_END, NULL, 0);
        printf("asked %d: %s\n", asked, purr_embed_refused(embed));
        const bool kicked = purr_embed_request(embed, PURR_REQUEST_KICK, "out", 1);
        printf("asked %d: %s\n", kicked, purr_embed_refused(embed));
        return true;
    }
    if (strcmp(name, "open-here") == 0) {
        if (!s->server || !s->open) return false;
        printf("open here, consensus %d\n", s->consensus);
        return true;
    }
    if (strcmp(name, "no-room") == 0) { // Open on its port alone, its room having failed
        if (!s->server || !s->open || s->room[0] || !s->message[0]) return false;
        printf("no room: %s\n", s->message);
        return true;
    }
    if (strcmp(name, "gone") == 0) {
        if (s->disconnects == disconnects) return false;
        disconnects = s->disconnects;
        printf("gone %u, server %d: %s\n", (unsigned)s->reason, s->server, s->message);
        return true;
    }
    if (strcmp(name, "opens") == 0) { // Both at once, before the match held has started
        purr_embed_request(embed, PURR_REQUEST_START, NULL, 0);
        return purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, PURR_PORT_UNSAID);
    }
    if (strcmp(name, "rooms") == 0) return (rooms_in = value) != NULL;
    if (strcmp(name, "level") == 0) return level == atoi(value);
    if (strcmp(name, "forget") == 0) return (seen_in = -1) < 0; // What the next match is first seen in is asked
    if (strcmp(name, "solo") == 0) {
        if (s->consensus || !s->server || !ticks) return false;
        printf("solo in %d\n", level);
        return true;
    }
    if (strcmp(name, "players") == 0) return players == atoi(value);
    if (strcmp(name, "ticks") == 0) return ticks >= atoi(value);
    if (strcmp(name, "runs") == 0) { // So many frames where what the game's filter leaves out was behind what it predicts
        if (began) ran_apart = ran_wrong = 0;
        if (ran_apart < atoi(value)) return false;
        printf("ran %d steps, %d frames the wrong way\n", ran_ahead, ran_wrong);
        return true;
    }
    if (strcmp(name, "hold") == 0) return holding = true;
    if (strcmp(name, "release") == 0) return !(holding = false);
    if (strcmp(name, "held") == 0) return held >= atoi(value);
    if (strcmp(name, "reloaded") == 0) return reloaded;
    if (strcmp(name, "bump") == 0) return (to_bump = 1) != 0;
    if (strcmp(name, "bumps") == 0) return bumps == atoi(value);
    if (strcmp(name, "tally") == 0) { // `<field>=<value>`: changed as an Inspector does, and shown there at once
        static int values[300];
        char field[32] = "";
        int to = 0;
        uint32_t type, offset, size;
        if (sscanf(value, "%31[a-z]=%d", field, &to) != 2 || !tally_at(field, &type, &offset, &size) || size > sizeof values) {
            printf("FAIL: Tally has no field for %s\n", value);
            exit(2);
        }
        for (uint32_t i = 0; i < size / 4u; i++) values[i] = to;
        const bool goes = purr_embed_match_field(embed, type, offset, 0, 0, values, size);
        printf("changed %d, shows %s: %s\n", goes, inspected(field) == to ? "it" : "another", goes ? "" : purr_embed_refused(embed));
        return true;
    }
    if (strcmp(name, "shows") == 0) { // What tally: changed, here or on another machine
        char field[32] = "";
        int to = 0;
        return sscanf(value, "%31[a-z]=%d", field, &to) == 2 && inspected(field) == to;
    }
    if (strcmp(name, "editable") == 0) return !purr_embed_match_fixed(embed)[0];
    if (strcmp(name, "fixed") == 0) {
        const char *why = purr_embed_match_fixed(embed);
        if (why[0]) printf("fixed: %s\n", why);
        return why[0] != 0;
    }
    if (strcmp(name, "pause") == 0) return purr_embed_pause(embed, true);
    if (strcmp(name, "resume") == 0) return purr_embed_pause(embed, false);
    if (strcmp(name, "wait") == 0) return waited * 1000.0 >= atof(value);
    if (strcmp(name, "frames") == 0) return (frame_takes = atof(value)) >= 0.0; // Every frame takes so many ms, as while a level loads
    if (strcmp(name, "busy") == 0) return (tick_takes = atof(value)) >= 0.0;
    if (strcmp(name, "drums") == 0) return (drums = atof(value)) >= 0.0;
    if (strcmp(name, "until") == 0) { // The file is there: whoever runs the test says when
        FILE *there = fopen(value, "rb");
        if (there) fclose(there);
        waited = 0.0;
        return there != NULL;
    }
    if (strcmp(name, "keeps") == 0) { // Time travel on, as an editor's window has it
        purr_embed_travel_keep(embed, 10.0f);
        return true;
    }
    if (strcmp(name, "travels") == 0) { // `value` ticks of the match kept one after another, and as many more behind a pause
        static bool live, paused;
        static uint32_t first, held_at, starts;
        const uint32_t many = (uint32_t)atoi(value);
        purr_embed_travel t;
        purr_embed_travel_of(embed, &t);
        if (began) live = paused = false, held_at = starts = 0;
        if (!live) {
            live = t.state == PURR_TRAVEL_LIVE;
            first = t.first;
            return false;
        }
        if (live && !paused && held_at) return t.state == PURR_TRAVEL_LIVE && t.last > held_at + many / 2u; // It went on meanwhile
        // A machine held up past the worlds its client keeps starts over from the latest: twice at most, while it's live
        if (!paused && t.state == PURR_TRAVEL_LIVE && t.first > first && t.first <= t.last && starts < 2u) first = t.first, starts++;
        const uint32_t can = PURR_TRAVEL_CAN_PAUSE | PURR_TRAVEL_CAN_CONTINUE | PURR_TRAVEL_CAN_SAVE;
        if (t.state != (paused ? PURR_TRAVEL_PAUSED : PURR_TRAVEL_LIVE) || t.first != first || t.followed != 1u
            || (t.can & can) != PURR_TRAVEL_CAN_PAUSE || (paused && t.shown != held_at)) {
            printf("FAIL: time travel is in state %u at tick %u of %u to %u, followed %d, can %x: %s\n", (unsigned)t.state,
                   (unsigned)t.shown, (unsigned)t.first, (unsigned)t.last, t.followed, (unsigned)t.can, t.why);
            exit(2);
        }
        if (!paused) {
            if (t.last < first + many) return false;
            paused = purr_embed_pause(embed, true);
            held_at = t.last;
            waited = 0.0;
        } else if (waited > (double)many / 50.0) {
            paused = !purr_embed_pause(embed, false);
        }
        return false;
    }
    if (strcmp(name, "talks") == 0) { // It has heard `value` packets of others, whom it sends some from here on
        if (!voice) {
            voice = purr_embed_packet_type(embed, "Test.Voice", "data:bytes");
            if (!voice || !purr_embed_hear_packets(embed, &voice, 1)) printf("FAIL: no packets: %s\n", purr_embed_refused(embed));
        }
        return heard_said >= atoi(value);
    }
    if (strcmp(name, "unheard") == 0) { // Nobody can hear one
        const uint32_t type = purr_embed_packet_type(embed, "Test.Voice", "data:bytes");
        printf("sent %d: %s\n", purr_embed_send_packet(embed, type, NULL, 0, "", 0), purr_embed_refused(embed));
        return true;
    }
    if (strcmp(name, "stay") == 0) {
        waited = 0.0;
        return false;
    }
    printf("FAIL: no step is called %s\n", name);
    exit(2);
}

// What a held start opens with, as Unity gives it the scenes open: one command a level
static void open_in(const purr_embed_status *s)
{
#ifdef CONSENSUS_REBUILD
    (void)s;
#else
    const char *in = !s->start_held ? NULL : s->start_held == 2u && rooms_in ? rooms_in : starts_in;
    for (; in && *in; in++) {
        const uint32_t place = purr_game_layout.type_count + 1u; // The game's second command
        const Place value = {.level = *in - '0'};
        if (!purr_embed_opening(embed, place, &value, sizeof value)) printf("FAIL: the opening isn't taken\n");
    }
#endif
}

// A packet about every 30 ms, as a voice chat sends them, and those that came: each is whole, and another player's
static void talk(const purr_embed_status *s, const float seconds)
{
    static float since;
    static uint8_t frame_said[120];
    uint32_t sender, type, size;
    for (const uint8_t *data; voice && (data = purr_embed_packet_next(embed, &sender, &type, &size)) != NULL;) {
        bool whole = type == voice && size == sizeof frame_said && sender != s->player;
        for (uint32_t i = 1; whole && i < size; i++) whole = data[i] == (uint8_t)(data[0] + i);
        if (!whole) printf("FAIL: a packet of type %08x with %u bytes came from player %u\n", (unsigned)type, (unsigned)size, (unsigned)sender);
        heard_said++;
    }
    since += seconds;
    if (!voice || since < 0.03f || s->consensus != 2u || s->state != PURR_SESSION_CONNECTED) return;
    since = 0.0f;
    said++;
    for (uint32_t i = 0; i < sizeof frame_said; i++) frame_said[i] = (uint8_t)(said + i);
    purr_embed_send_packet(embed, voice, NULL, 0, frame_said, sizeof frame_said);
}

// The room another program's network has the match in, once the match asks for one, and who is in it
static void name_room(void)
{
    purr_embed_network n;
    purr_embed_network_of(embed, &n);
    if (route[0] && n.ask == PURR_EMBED_NETWORK_JOIN && n.serial != given) {
        char all[sizeof n.text + sizeof route + 1];
        snprintf(all, sizeof all, "%s\n%s", n.text, route);
        given = n.serial;
        if (purr_embed_consensus_room(embed, n.serial + 1u, all, port, makes)) printf("FAIL: a room for another match is taken\n");
        if (!purr_embed_consensus_room(embed, n.serial, all, port, makes)) printf("FAIL: the room isn't taken\n");
        if (purr_embed_consensus_room(embed, n.serial, all, port, makes)) printf("FAIL: a second room is taken\n");
    }
    uint64_t who[2];
    for (uint32_t way; (way = purr_embed_consensus_roster(embed, who)) != 0;)
        printf("roster %x %x by %u\n", (unsigned)who[0], (unsigned)who[1], (unsigned)way);
}

#ifndef CONSENSUS_REBUILD
static purr_game busy_game; // The test's, whose ticks take as long as `busy` says

static void take(const double ms)
{
    for (const uint64_t from = purr_time_now_ns(); (double)(purr_time_now_ns() - from) < ms * 1e6;) {}
}

// A tick that takes long waits for the relay to have what was pressed as its frame began, where the test's relay says what
// it has (PURR_TEST_PRESSED: a file with a byte for each time another input came). A program that sends its inputs before
// its ticks has them there however late the relay reads them, and one that sends after never does
#define PRESS_WAITS 500.0
static long pressed = -1;  // How many the relay had as the frame began, until a tick of it waited
static const char *press;  // What became of it

static long relay_had(void)
{
    const char *const path = getenv("PURR_TEST_PRESSED");
    FILE *const file = path ? fopen(path, "rb") : NULL;
    if (!file) return -1;
    const long had = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    fclose(file);
    return had;
}

static void wait_for_relay(void)
{
    if (pressed < 0) return;
    press = "late";
    for (const uint64_t from = purr_time_now_ns(); (double)(purr_time_now_ns() - from) < PRESS_WAITS * 1e6; take(0.5)) {
        if (relay_had() <= pressed) continue;
        press = "first";
        break;
    }
    pressed = -1;
}

static void busy_tick(void *world, const purr_jobs *jobs)
{
    purr_host_game_api.game->tick(world, jobs);
    take(tick_takes);
    wait_for_relay();
}

static void busy_events(void *world, const purr_jobs *jobs, purr_event_log *log)
{
    purr_host_game_api.game->tick_events(world, jobs, log);
    take(tick_takes);
    wait_for_relay();
}
#endif

static int frame(void *user, const float seconds)
{
    (void)user;
    purr_embed_input input = {0};
    const bool drum = drums > 0.0 && (drummed += seconds * 1000.0) > drums;
    if (drum) {
        holding = !holding;
        drummed = 0.0;
    }
#ifndef CONSENSUS_REBUILD
    press = NULL;
    pressed = drum && tick_takes > 0.0 ? relay_had() : -1;
#endif
    if (holding) input.keys[SPACE / 8u] |= (uint8_t)(1u << SPACE % 8u);
    // A thread of the match's own (Separate Thread, purr_embed_frame_begin), where the test asks for it
    static int asks = -1, beside, here;
    if (asks < 0) asks = getenv("PURR_TEST_BESIDE") != NULL;
    if (asks && purr_embed_frame_begin(embed, seconds, &input, 640.0f, 360.0f)) {
        purr_embed_frame_ready(embed, true);
        beside++;
    } else {
        purr_embed_frame(embed, seconds, &input, 640.0f, 360.0f);
        here++;
    }
#ifndef CONSENSUS_REBUILD
    if (press) printf("press %s\n", press); // (A frame may have no tick to run)
#endif
    name_room();
    say_log();
    say_told();
#ifdef CONSENSUS_REBUILD
    hear_library();
    tool_frame();
#endif
    waited += seconds;
    purr_embed_status s;
    purr_embed_status_of(embed, &s);
    open_in(&s);
    talk(&s, seconds);
    if (s.region[0] && (s.consensus != 2u || !s.room[0])) printf("FAIL: in no Consensus room, and its region is '%s'\n", s.region);
    if (s.join_progress != 0.0f && s.join_progress < progress) went_back = true;
    progress = s.join_progress;
    if (step < step_count) { // One a frame at most, so what it saw is of the match as that step left it
        char name[64];
        const char *colon = strchr(steps[step], ':');
        snprintf(name, sizeof name, "%.*s", colon ? (int)(colon - steps[step]) : 63, steps[step]);
        const bool began = !entered;
        entered = true;
        if (over(name, colon ? colon + 1 : "", began, &s)) {
            printf("did %s\n", steps[step]);
            if (!s.start_held) { // One it asked for just now
                purr_embed_status_of(embed, &s);
                open_in(&s);
            }
            step++;
            entered = false;
            waited = 0.0;
        } else if (waited > 20.0) {
            printf("FAIL: %s didn't come; state %u, server %d, open %d, consensus %d, room '%s', %d ticks, %d players, "
                   "%d held, %d bumps, message '%s'\n", steps[step], (unsigned)s.state, s.server, s.open, s.consensus,
                   s.room, ticks, players, held, bumps, s.message);
            fflush(stdout);
            return 1;
        }
    }
    fflush(stdout);
    for (const uint64_t from = purr_time_now_ns(); (double)(purr_time_now_ns() - from) < frame_takes * 1e6;) {}
    if (step < step_count) return PURR_KEEP_RUNNING;
    purr_embed_destroy(embed);
    if (asks) printf("frames: %d beside, %d here\n", beside, here);
    printf("done\n");
    fflush(stdout);
    return 0;
}

int main(int argc, char **argv)
{
    int own = 1;
    while (own < argc && strcmp(argv[own], "--") != 0) own++;
    steps = argv + own + 1;
    step_count = argc - own - 1;
    lay_leave_seconds = 20.0; // As any step has: a relay on a busy machine can take over 2 seconds to hear a goodbye
    argv[own++] = (char *)"--start"; // In the place of the "--": a run with no --host or --join is in a match of its own
#if defined(__wasm__)
    purr_platform_open_headless(&(purr_headless_desc){.width = 64, .height = 64});
#endif
    bool development = false; // A developer's build of the game, as `purr build --dev` makes it: this one is a release's
    if (step_count && strncmp(steps[0], "as:", 3) == 0) {
        in_editor = !strcmp(steps[0] + 3, "editor");
        development = !strcmp(steps++[0] + 3, "development");
        step_count--;
    }
    if (step_count && strncmp(steps[0], "starts:", 7) == 0) {
        starts_in = steps++[0] + 7;
        step_count--;
    }
#ifdef CONSENSUS_REBUILD
    (void)development;
    embed = purr_embed_create(&(purr_embed_desc){.library_dir = getenv("PURR_TEST_BUILDS"), .argc = own, .argv = argv, .editor = in_editor});
    if (embed && getenv("PURR_TEST_TOOL")) purr_embed_consensus_registers(embed, true);
#else
    static purr_embed_game built;
    built = *purr_host_game_api.embed;
    built.development = development;
    static purr_host_game game;
    game = purr_host_game_api;
    game.embed = &built;
    busy_game = *game.game;
    busy_game.tick = busy_tick;
    if (busy_game.tick_events) busy_game.tick_events = busy_events;
    game.game = &busy_game;
    embed = purr_embed_create(&(purr_embed_desc){.game = &game, .argc = own, .argv = argv, .start_held = starts_in != NULL, .editor = in_editor});
#endif
    if (!embed) {
        printf("FAIL: the embed didn't start\n");
        return 1;
    }
    purr_embed_status at_first;
    purr_embed_status_of(embed, &at_first);
    open_in(&at_first);
#if defined(__wasm__)
    purr_platform_run(frame, NULL);
#else
    uint64_t last = purr_time_now_ns();
    for (;;) {
#ifdef _WIN32
        Sleep(4);
#else
        nanosleep(&(struct timespec){0, 4000000}, NULL);
#endif
        const uint64_t now = purr_time_now_ns();
        const int code = frame(NULL, (float)((double)(now - last) * 1e-9));
        last = now;
        if (code != PURR_KEEP_RUNNING) return code;
    }
#endif
}
