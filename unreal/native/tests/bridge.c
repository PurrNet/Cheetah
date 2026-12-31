// Unreal's bridge (purr_unreal.h) driven as the plugin drives it, with no Unreal: `bridge <purr_unreal> <game folder>`.
// A folder with no game is refused with what to do; a game starts once, runs, and shows its entities, their parents,
// their fields and what it logged.

#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program.h"

static int logged, problems;
static char typed[64]; // The last of the game's "typed ..." lines

static void said(void *user, const purr_unreal_weight weight, const char *text, const uint32_t size, const char *file, const uint32_t line)
{
    (void)user;
    (void)file;
    (void)line;
    if (weight == PURR_UNREAL_LINE && size == 15 && memcmp(text, "the cart is off", 15) == 0) logged++;
    if (weight == PURR_UNREAL_LINE && size > 6 && size < sizeof typed && memcmp(text, "typed ", 6) == 0) {
        memcpy(typed, text, size);
        typed[size] = '\0';
    }
    if (weight == PURR_UNREAL_ERROR) {
        problems++;
        printf("     %.*s\n", (int)size, text);
    }
}

static bool wait_frame(const purr_unreal_api *purr, purr_unreal_match *m, const purr_unreal_input *in)
{
#ifdef _WIN32
    Sleep(10);
#else
    nanosleep(&(struct timespec){.tv_nsec = 10000000}, NULL);
#endif
    const bool ran = purr->frame(m, 0.01f, 1280, 720, in);
    purr->log(m, said, NULL);
    return ran;
}

// Frames until `consensus` is what the status says and `hands` players are in the match, or 20 seconds
static bool in_room(const purr_unreal_api *purr, purr_unreal_match *m, const uint8_t consensus, const uint32_t hands,
                    purr_unreal_status *s)
{
    for (int i = 0; i < 2000; i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, s);
        uint32_t seen = 0;
        for (uint32_t row = 0; row < purr->entity_count(m); row++) seen += purr->has(m, row, "Hand");
        if (s->consensus == consensus && s->in_match && seen == hands) return true;
    }
    printf("     consensus %u state %u room \"%s\" message \"%s\"\n", s->consensus, s->state, s->room, s->message);
    return false;
}

// Whether the status comes to say how much goes over the network a second, which it knows a little after a match began
static bool counted(const purr_unreal_api *purr, purr_unreal_match *m, purr_unreal_status *s)
{
    for (int i = 0; i < 400 && !(s->sent_rate && s->received_rate); i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, s);
    }
    return s->sent_rate && s->received_rate;
}

// Whether the status says the room's region, which it can know a moment after the room's code
static bool in_region(const purr_unreal_api *purr, purr_unreal_match *m, const char *region, purr_unreal_status *s)
{
    for (int i = 0; i < 1000 && strcmp(s->region, region) != 0; i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, s);
    }
    return strcmp(s->region, region) == 0;
}

// `bridge <purr_unreal> <game folder> join <code> <project key>`: the second machine of a match Unreal hosts
// (unreal/tests/run.mjs). It only dials out: nothing here listens
static int join(const purr_unreal_api *purr, char **argv)
{
    char why[1024] = "";
    purr_unreal_match *m = purr->open(argv[2], argv[5], PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) return printf("FAIL the joiner's game didn't start: %s\n", why), 1;
    purr_unreal_input in = {0};
    const int w = purr->key("w");
    in.keys[w / 8] |= (uint8_t)(1u << w % 8);
    uint32_t hands = 0, mine = 0;
    int going = 0;
    purr_unreal_status s = {0};
    // Unreal's match has a check of who joins (PurrJoinTest.cpp): the word it doesn't know, then the one it does
    purr->authenticates(m, true);
    wait_frame(purr, m, NULL);
    purr->status(m, &s);
    const uint32_t before = s.disconnects;
    purr->request(m, PURR_UNREAL_JOIN, argv[4], 0);
    for (int i = 0; i < 2000 && !(s.disconnects > before && s.message[0]); i++) {
        wait_frame(purr, m, NULL);
        if (purr->proof_wanted(m)) purr->prove(m, "wrong", 5);
        purr->status(m, &s);
    }
    printf("     reason %u message \"%s\"\n", s.reason, s.message);
    check(s.reason == 10 && strcmp(s.message, "wrong isn't the word. Schönen Tag!") == 0, "who Unreal's authenticator denies reads what it said");
    check(purr->request(m, PURR_UNREAL_JOIN, argv[4], 0), "a room can be asked for by its code");
    for (int i = 0; i < 2000 && !(hands == 2 && going > 60 && s.verified_tick > 60); i++) {
        wait_frame(purr, m, &in);
        if (purr->proof_wanted(m)) purr->prove(m, "sesame", 6);
        purr->status(m, &s);
        hands = mine = 0;
        for (uint32_t row = 0; row < purr->entity_count(m); row++) {
            purr_unreal_entity e;
            if (!purr->has(m, row, "Hand") || !purr->entity(m, row, &e)) continue;
            hands++;
            if (e.mine && ++mine) purr->read(m, row, "Hand", "going", &going, sizeof going);
        }
    }
    printf("     state %u player %u hands %u going %d verified %u message \"%s\"\n", s.state, s.player, hands, going,
           s.verified_tick, s.message);
    check(hands == 2 && mine == 1 && !s.server, "both machines' players are in the match, and one is this machine's");
    uint32_t who[4] = {0};
    check(purr->players(m, who, 4) == 2 && who[0] < who[1] && (who[0] == s.player || who[1] == s.player), "a guest is told of both, in their order");
    check(counted(purr, m, &s), "and what it sends and receives a second is counted");
    check(going > 60 && s.resyncs == 0, "its player goes on, with no resync");
    const uint32_t left = s.disconnects;
    check(purr->request(m, PURR_UNREAL_JOIN, "ZZZZZZ", 0), "another room can be asked for");
    for (int i = 0; i < 2000 && !(s.disconnects > left && s.message[0]); i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, &s);
    }
    printf("     reason %u message \"%s\"\n", s.reason, s.message);
    check(s.disconnects > left && s.reason != 0, "a code no room has is said to have failed");
    check(s.state == 0 && purr->request(m, PURR_UNREAL_START, NULL, 0), "a match of its own can be asked for after it");
    check(in_room(purr, m, 0, 1, &s) && s.server && s.state == 2, "and it plays alone again");
    purr->close(m);
    return failed ? 1 : 0;
}

// Says the build a room waits for, which rooms.mjs registers and answers. False where it's gone, or none waits
static bool registers(const purr_unreal_api *purr, purr_unreal_match *m)
{
    uint8_t build[32];
    uint32_t players = 0;
    bool waits = false;
    for (int i = 0; i < 2000 && !waits; i++) {
        wait_frame(purr, m, NULL);
        waits = purr->consensus_unregistered(m, build, &players);
    }
    check(waits, "it waits for the build to be registered");
    printf("build ");
    for (int i = 0; i < 32; i++) printf("%02x", build[i]);
    printf(" %u\n", players);
    fflush(stdout);
    char line[16];
    return fgets(line, sizeof line, stdin) && waits;
}

// `bridge <purr_unreal> <game folder> room <project key> <region>` opens a Consensus room, its build registered as Unreal's
// editor does it, and `... enter <code> <project key>` is another machine's (rooms.mjs), which stays when it leaves. Two run
// with `... meet <code> <project key>` both open the room of that code, and are in one
// The two machines of a room tell each other what they hear, as PurrPacketsTest.cpp's do: a note with a 1 to everyone and one
// with a 4 to the other by its number, and with a 2 too once this one has heard both. A 64 goes to a list of no players
static bool talks(const purr_unreal_api *purr, purr_unreal_match *m)
{
    const uint32_t note = purr->packet_type(m, "purrtest.remark", "{number:i32,words:text}");
    if (!note || !purr->hear_packets(m, &note, 1)) return printf("     %s\n", purr->refused(m)), false;
    uint8_t packet[] = {0, 0, 0, 0, 6, 'n', 'a', 't', 'i', 'v', 'e'}; // An int32, then its letters and how many they are
    uint32_t heard = 0, other = 0, refused = 0, wrong = 0;
    int after = 0;
    for (int i = 0; i < 4000 && after < 20; i++) {
        if (i % 4 == 0) { // Under the 60 of a type a second that go
            const uint8_t too = (heard & 5u) == 5u ? 2 : 0;
            packet[0] = (uint8_t)(1 | too);
            refused += !purr->send_packet(m, note, NULL, 0, packet, sizeof packet);
            packet[0] = (uint8_t)(4 | too);
            if (other && i % 8) refused += !purr->send_packet(m, note, &other, 1, packet, sizeof packet);
            packet[0] = 64;
            if (i % 8 == 0) refused += !purr->send_packet(m, note, &other, 0, packet, sizeof packet);
            after += too && (heard & 2u);
        }
        wait_frame(purr, m, NULL);
        uint32_t sender, type, size;
        for (const uint8_t *came; (came = purr->packet_next(m, &sender, &type, &size)) != NULL;) {
            wrong += type != note || size < 5u || came[4] != size - 5u; // (a graph of the editor's sends no words)
            heard |= came[0];
            other = sender;
        }
    }
    const bool well = (heard & 7u) == 7u && !(heard & 64u) && !refused && !wrong && purr->hear_packets(m, NULL, 0);
    if (!well) printf("     heard %u from %u, %u refused (%s), %u wrong\n", heard, other, refused, purr->refused(m), wrong);
    return well;
}

static int rooms(const purr_unreal_api *purr, char **argv)
{
    const bool opens = strcmp(argv[3], "room") == 0, meets = strcmp(argv[3], "meet") == 0;
    char why[1024] = "";
    purr_unreal_match *m = purr->open(argv[2], argv[opens ? 4 : 5], PURR_UNREAL_CONSENSUS, opens ? argv[5] : "", meets ? argv[4] : "", why, sizeof why);
    check(m != NULL, "the game starts with Consensus");
    if (!m) return printf("     %s\n", why), 1;
    purr_unreal_status s = {0};
    if (opens) {
        purr->consensus_registers(m, true);
        for (int i = 0; i < 30; i++) wait_frame(purr, m, NULL);
        purr->status(m, &s);
        check(!s.state && !s.start_held && !s.verified_tick, "and is in no match while nothing starts one");
        check(purr->request(m, PURR_UNREAL_START, NULL, 0) && in_room(purr, m, 0, 1, &s) && s.server && !s.region[0], "it plays alone at first");
        const uint32_t left = s.disconnects;
        for (int go = 0; go < 2; go++) {
            check(purr->request(m, PURR_UNREAL_OPEN, NULL, 0), "a room can be asked for");
            if (!registers(purr, m)) return 1;
            purr->consensus_registered(m, go ? NULL : "Sign in to PurrNet first.");
            for (int i = 0; i < 200 && !go && s.disconnects == left; i++) {
                wait_frame(purr, m, NULL);
                purr->status(m, &s);
            }
            if (!go) check(s.disconnects == left + 1 && !strcmp(s.message, "Sign in to PurrNet first."), "why it couldn't be is what the game hears");
        }
    } else if (meets) {
        check(purr->request(m, PURR_UNREAL_OPEN, NULL, 0), "a room of a code of its own can be asked for");
    } else {
        check(purr->request(m, PURR_UNREAL_JOIN, argv[4], 0), "its code can be joined by");
    }
    check(in_room(purr, m, 2, opens ? 1 : 2, &s) && s.room[0] && !s.server, "it's in the room, whose match no player runs");
    if (meets) check(strcmp(s.room, argv[4]) == 0, "which has that code");
    check(in_region(purr, m, "france", &s), "and says its region");
    printf("room %s\n", s.room);
    fflush(stdout);
    if (opens) check(in_room(purr, m, 2, 2, &s), "another machine comes in");
    uint32_t who[4] = {0};
    check(purr->players(m, who, 4) == 2 && who[0] < who[1] && (who[0] == s.player || who[1] == s.player), "both are said to be in it, in their order");
    check(counted(purr, m, &s), "and what it sends and receives a second is counted");
    check(talks(purr, m), "they hear each other's packets, and none sent to a list of nobody");
    printf("both\n");
    fflush(stdout);
    if (!fgets(why, sizeof why, stdin)) return 1;
    const uint32_t tick = s.verified_tick;
    if (!opens) {
        for (int i = 0; i < 2000 && s.verified_tick < tick + 60; i++) {
            wait_frame(purr, m, NULL);
            purr->status(m, &s);
        }
        check(s.verified_tick >= tick + 60 && s.consensus == 2 && !s.resyncs, "the match goes on without the machine that opened it");
    }
    purr->close(m);
    return failed ? 1 : 0;
}

static uint32_t those(const purr_unreal_api *purr, purr_unreal_match *m, const char *component)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) count += purr->has(m, i, component);
    return count;
}

// The level the match shows, by its number, -1 for none
static int level_shown(const purr_unreal_api *purr, purr_unreal_match *m)
{
    int which = -1;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) purr->read(m, i, "UnrealLevel", "which", &which, sizeof which);
    return which;
}

// Frames until the match shows `level` with `keepers` of its Actors, the one of the level it streams and no door of the
// first one's, or 10 seconds. With `never`, a frame that shows anything else is a failure
static bool in_level(const purr_unreal_api *purr, purr_unreal_match *m, const int level, const uint32_t keepers, const bool never)
{
    for (int i = 0; i < 1000; i++) {
        const int now = level_shown(purr, m);
        if (now == level && those(purr, m, "AKeeper") == keepers && !those(purr, m, "ADoor") && those(purr, m, "AStreamed") == 1) return true;
        if (never && now >= 0) break;
        wait_frame(purr, m, NULL);
    }
    printf("     level %d keepers %u doors %u streamed %u\n", level_shown(purr, m), those(purr, m, "AKeeper"), those(purr, m, "ADoor"),
           those(purr, m, "AStreamed"));
    return false;
}

// `bridge <purr_unreal> <folder of compiler/unreal/tests/levels and streams> level <project key> <late|start>`: a match whose
// door opened another level, which streamed one, is opened as a room, which begins there, on this machine and on one that
// enters it (`bridge ... follow <code> <project key>`). `late`, and `follow-late` there: its opening missed the room's first
// tick, and comes as any command
static int levels(const purr_unreal_api *purr, char **argv)
{
    const bool opens = strcmp(argv[3], "level") == 0, late = strcmp(argv[opens ? 5 : 3], opens ? "late" : "follow-late") == 0;
    const int32_t next = 1, none = 7;
    const purr_unreal_value value = {.data = &next, .size = 4}, other = {.data = &none, .size = 4};
    char why[1024] = "";
    purr_unreal_match *m = purr->open(argv[2], argv[opens ? 4 : 5], PURR_UNREAL_CONSENSUS, "", "", why, sizeof why);
    if (!m) return printf("FAIL the game didn't start: %s\n", why), 1;
    purr_unreal_status s;
    purr->request(m, PURR_UNREAL_START, NULL, 0);
    purr->status(m, &s);
    check(s.start_held == 1, "its first match waits to be told what it opens in");
    if (opens) {
        purr->consensus_registers(m, true);
        for (int i = 0; i < 1000 && level_shown(purr, m) < 0; i++) wait_frame(purr, m, NULL);
        check(level_shown(purr, m) == 0 && those(purr, m, "ADoor") == 1, "told nothing, it's the level it's built from");
        check(!purr->opening(m, "Unreal.Levels.Begin", &value, 1, why, sizeof why) && strstr(why, "no start is waiting"),
              "a match that runs takes no opening");
        check(in_level(purr, m, 1, 2, false), "its door opens the next one");
        check(purr->request(m, PURR_UNREAL_OPEN, NULL, 0), "a room can be asked for there");
        purr->status(m, &s);
        check(s.start_held == 2, "its match waits to be told what it opens in");
        check(!purr->opening(m, "Unreal.Levels.Start", &value, 1, why, sizeof why) && strstr(why, "no such command"), "by a command it has");
        check(purr->opening(m, "Unreal.Levels.Begin", &other, 1, why, sizeof why) &&
              purr->opening(m, "Unreal.Levels.Begin", &value, 1, why, sizeof why) &&
              purr->opening(m, "Unreal.Streams.Begin", &value, 1, why, sizeof why), "the levels this one is in");
        if (!registers(purr, m)) return 1;
        purr->consensus_registered(m, NULL);
    } else {
        check(purr->request(m, PURR_UNREAL_JOIN, argv[4], 0), "its code can be joined by");
    }
    bool in = false;
    for (int i = 0; i < 2000 && !in; i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, &s);
        in = s.consensus == 2 && s.in_match;
    }
    check(in && s.room[0] && !s.server, "it's in the room");
    check(in_level(purr, m, 1, late ? 2 : 1, !late), late ? "the level is opened as its opening comes" : "whose match begins in the level it was opened in");
    printf("room %s\n", s.room);
    fflush(stdout);
    if (!fgets(why, sizeof why, stdin)) return 1;
    check(in_level(purr, m, 1, late ? 2 : 1, true) && s.consensus == 2, "and is there still");
    purr->close(m);
    return failed ? 1 : 0;
}

// A command's struct, with text, a list and a list of structs in it, arrives as it was given
static void sent_whole(const purr_unreal_api *purr, purr_unreal_match *m, const uint32_t cart)
{
    const int32_t before = -3, weights[] = {5, -6, 7}, wheels[] = {1, 0};
    const uint8_t kinds[] = {9, 200};
    const float at[2][3] = {{1, 2.5f, 3}, {4, 5, -6}};
    purr_unreal_value crates[2][2], load[4], values[3];
    char why[512] = "";
    for (int i = 0; i < 2; i++) {
        crates[i][0] = (purr_unreal_value){.data = &kinds[i], .size = 1};
        crates[i][1] = (purr_unreal_value){.data = at[i], .size = sizeof at[i]};
    }
    const purr_unreal_value both[] = {{.kind = PURR_UNREAL_STRUCT, .count = 2, .parts = crates[0]}, {.kind = PURR_UNREAL_STRUCT, .count = 2, .parts = crates[1]}};
    load[0] = both[0];
    load[1] = (purr_unreal_value){.kind = PURR_UNREAL_TEXT, .data = "caf\xC3\xA9", .size = 5};
    load[2] = (purr_unreal_value){.kind = PURR_UNREAL_LIST, .data = weights, .size = 4, .count = 3};
    load[3] = (purr_unreal_value){.kind = PURR_UNREAL_LIST, .count = 2, .parts = both};
    values[0] = (purr_unreal_value){.data = &before, .size = 4};
    values[1] = (purr_unreal_value){.kind = PURR_UNREAL_STRUCT, .count = 4, .parts = load};
    values[2] = (purr_unreal_value){.kind = PURR_UNREAL_LIST, .data = wheels, .size = 4, .count = 2};
    purr_unreal_entity e = {0};
    purr->entity(m, cart, &e);
    check(purr->command(m, "Cart_Put", e.birth, e.lineage, values, 3, why, sizeof why), "a command takes a struct with text and lists");
    for (int i = 0; i < 10; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    purr_unreal_field had = {0};
    purr_unreal_rows holds = {0};
    const uint8_t *text = NULL;
    uint32_t size = 0;
    const uint32_t hold = purr->type(m, "Hold");
    if (purr->field(m, hold, "had", &had) && purr->rows(m, hold, &holds) && holds.count == 1) purr->bytes(m, holds.values + had.offset, &text, &size);
    printf("     \"%.*s\" %s\n", (int)size, text ? (const char *)text : "", why);
    const char *const whole = "-3 9 2.5 caf\xC3\xA9 5 -6 7 9:3 200:-6 Back Front";
    check(size == strlen(whole) && memcmp(text, whole, size) == 0, "...and has all of it, each where the match's struct has it");
    load[2].count = load[3].count = load[1].size = 0;
    load[2].size = 0; // An empty TArray doesn't say
    check(purr->command(m, "Cart_Put", e.birth, e.lineage, values, 3, why, sizeof why), "with none in them too");
    load[1].data = &before;
    load[1].size = 4;
    check(!purr->command(m, "Cart_Put", e.birth, e.lineage, values, 3, why, sizeof why) && strstr(why, "was given text for `load.label` that isn't UTF-8"), "bytes that aren't text are refused");
    values[1].count = 3;
    check(!purr->command(m, "Cart_Put", e.birth, e.lineage, values, 3, why, sizeof why) && strstr(why, "takes a Load for `load`, not a struct of 3 fields. Build the match again"), "and a struct of fewer fields");
}

enum { FRAMES_TO_HEAR_HOST_GONE = 2000, FRAMES_WITHOUT_HOST = 200 };

// `bridge <purr_unreal> <game folder> host <port> <project key>`: takes players until it's killed (rooms.mjs)
// `bridge <purr_unreal> <game folder> guest <port> <project key>`: joins it, and outlives it
static int address(const purr_unreal_api *purr, char **argv)
{
    const bool hosts = strcmp(argv[3], "host") == 0;
    const uint32_t port = (uint32_t)strtoul(argv[4], NULL, 10);
    char why[1024] = "";
    purr_unreal_match *m = purr->open(argv[2], argv[5], PURR_UNREAL_CONSENSUS, "", "", why, sizeof why);
    check(m != NULL, "the game starts with Consensus");
    if (!m) return printf("     %s\n", why), 1;
    purr_unreal_status s = {0};
    check(purr->request(m, PURR_UNREAL_START, NULL, 0) && in_room(purr, m, 0, 1, &s), "and plays alone at first");
    check(hosts ? purr->request(m, PURR_UNREAL_OPEN, NULL, port) : purr->request(m, PURR_UNREAL_CONNECT, "127.0.0.1", port),
          hosts ? "a port can be opened" : "an address can be connected to");
    wait_frame(purr, m, NULL);
    printf("asked\n");
    fflush(stdout);
    check(in_room(purr, m, 0, 2, &s), "both machines' players are in the match");
    printf("both\n");
    fflush(stdout);
    while (hosts) wait_frame(purr, m, NULL);
    const uint32_t left = s.disconnects;
    for (int i = 0; i < FRAMES_TO_HEAR_HOST_GONE && s.disconnects == left; i++) {
        wait_frame(purr, m, NULL);
        purr->status(m, &s);
    }
    printf("     reason %u message \"%s\"\n", s.reason, s.message);
    check(s.disconnects == left + 1, "it hears that its host is gone");
    bool runs = true;
    for (int i = 0; i < FRAMES_WITHOUT_HOST; i++) runs &= wait_frame(purr, m, NULL);
    purr->status(m, &s);
    printf("     in match %u quit %u state %u\n", s.in_match, s.quit, s.state);
    check(runs && !s.quit, "and runs on");
    purr->close(m);
    return failed ? 1 : 0;
}

static int cart_ticks(const purr_unreal_api *purr, purr_unreal_match *m)
{
    int ticks = -1;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) purr->read(m, i, "Cart", "ticks", &ticks, sizeof ticks);
    return ticks;
}

static char first[2048]; // The first problem said

static void keep_first(void *user, const purr_unreal_weight weight, const char *text, const uint32_t size, const char *file, const uint32_t line)
{
    said(user, weight, text, size, file, line);
    if (weight == PURR_UNREAL_ERROR && !first[0]) snprintf(first, sizeof first, "%.*s", (int)size, text);
}

// `bridge <purr_unreal> <folder of tests/drift> desync`: a match that reads a C static is caught by this machine alone
static int desync(const purr_unreal_api *purr, char **argv)
{
    char why[1024] = "";
    purr_unreal_match *m = purr->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) return printf("FAIL the game that leaks didn't start: %s\n", why), 1;
    purr->request(m, PURR_UNREAL_START, NULL, 0);
    for (int i = 0; i < 60; i++) {
        purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
        purr->log(m, keep_first, NULL);
    }
    check(problems == 0, "nothing is checked until it's asked for");
    purr->correction_smoothing(m, 0.5f);
    purr->log(m, keep_first, NULL);
    check(problems == 0, "a correction smoothing is taken");
    purr->correction_smoothing(m, -1.0f);
    purr->log(m, keep_first, NULL);
    check(problems == 1 && strstr(first, "can't be -1, so it stays 0.5"), "one that can't be is said, and changes nothing");
    problems = 0;
    first[0] = 0;
    purr->desync_check(m, true);
    for (int i = 0; i < 60; i++) {
        purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
        purr->log(m, keep_first, NULL);
    }
    check(!purr->console(m, "help", 0), "the release host has no console");
    check(problems == 3, "a match that reads what isn't its world's is said, three times at most");
    check(strstr(first, "gave a different result") && strstr(first, "Drift.leaked") && !strstr(first, "Drift.steady"), "with the field that differs alone");
    purr->desync_check(m, false);
    for (int i = 0; i < 30; i++) {
        purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
        purr->log(m, keep_first, NULL);
    }
    check(problems == 3, "and no more once it's off");
    purr->close(m);
    return failed ? 1 : 0;
}

// What the match measured of itself (purr_embed_profile_window's block): its ticks, and whether it names a system
static uint32_t measured(const purr_unreal_api *purr, purr_unreal_match *m, const char *system, bool *named)
{
    uint32_t size = 0, head[4] = {0};
    const uint8_t *block = purr->profile_window(m, 0, &size);
    if (!block || size < sizeof head) return 0;
    memcpy(head, block, sizeof head);
    const size_t n = strlen(system);
    for (uint32_t i = 0; named && i + n <= size; i++) *named |= memcmp(block + i, system, n) == 0;
    return head[0] == 1u ? head[3] : 0;
}

static void profiled(const purr_unreal_api *purr, purr_unreal_match *m)
{
    bool named = false;
    for (int i = 0; i < 5; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(measured(purr, m, "Drive", NULL) == 0, "nothing is timed until it's asked for");
    purr->profile(m, true);
    for (int i = 0; i < 70; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    const uint32_t ticks = measured(purr, m, "Drive", &named);
    check(named && ticks >= 56 && ticks <= 64, "then each tick is, with its systems by name");
    purr->profile(m, false);
    for (int i = 0; i < 5; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(measured(purr, m, "Drive", NULL) == ticks, "and off, what was measured stays as it was");
}

// What an input's Accumulate fields came to in the match: all that moved, and the ticks with a knock
static bool added_up(const purr_unreal_api *purr, purr_unreal_match *m, const float x, const float y, const int knocks)
{
    float nudged[2] = {0, 0};
    int knocked = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) {
        purr->read(m, i, "Hand", "nudged", nudged, 8);
        purr->read(m, i, "Hand", "knocks", &knocked, 4);
    }
    printf("     nudged %g %g knocks %d\n", (double)nudged[0], (double)nudged[1], knocked);
    return nudged[0] == x && nudged[1] == y && knocked == knocks;
}

// The player's input as the game's own code sets it, beside what Sample reads of the devices
static void own_input(const purr_unreal_api *purr, purr_unreal_match *m)
{
    char why[512] = "";
    const float turn = 30;
    uint8_t fire = 1;
    const uint8_t side = 2;
    const float by[2] = {0, 1};
    const purr_unreal_value parts[] = {{.data = &side, .size = 1}, {.data = by, .size = sizeof by}};
    const int32_t within = 8;
    const purr_unreal_named all[] = {
        {"turn", {.data = &turn, .size = 4}},
        {"fire", {.data = &fire, .size = 1}},
        {"lean", {.kind = PURR_UNREAL_STRUCT, .count = 2, .parts = parts}},
        {"in", {.data = &within, .size = 4}}, // As Unreal calls it
    };
    check(purr->set_input(m, "Controls", all, 4, false, why, sizeof why) == PURR_UNREAL_INPUT_SET, "the game's own code sets its input");
    fire = 0; // Let go before a tick saw it
    check(purr->set_input(m, "Controls", all, 4, false, why, sizeof why) == PURR_UNREAL_INPUT_SET, "and again");
    for (int i = 0; i < 20; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    float turned = 0, leant = 0;
    int fires = 0, in = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) {
        purr->read(m, i, "Hand", "turn", &turned, 4);
        purr->read(m, i, "Hand", "fires", &fires, 4);
        purr->read(m, i, "Hand", "leant", &leant, 4);
        purr->read(m, i, "Hand", "within", &in, 4);
    }
    printf("     turn %g fires %d leant %g within %d %s\n", (double)turned, fires, (double)leant, in, why);
    check(turned == 30 && leant == 3 && in == 8, "each tick has it, a struct in it laid out by the match");
    check(fires >= 1 && fires <= 2, "a press let go within a frame isn't lost, and isn't held");
    check(purr->set_input(m, "Aim", all, 1, false, why, sizeof why) == PURR_UNREAL_INPUT_REFUSED && strstr(why, "The match's input is Controls"),
          "a struct that isn't the match's input is refused with the one that is");
    const purr_unreal_named other = {"pitch", {.data = &turn, .size = 4}}, narrow = {"turn", {.data = &turn, .size = 2}};
    check(purr->set_input(m, "Controls", &other, 1, false, why, sizeof why) == PURR_UNREAL_INPUT_REFUSED && strstr(why, "has no pitch"), "and a field it hasn't");
    check(purr->set_input(m, "Controls", &narrow, 1, false, why, sizeof why) == PURR_UNREAL_INPUT_REFUSED && strstr(why, "takes a float for `turn`, not a value of 2 bytes, so it was built before"), "and one of another type");
    // What adds up is set by frames that come faster than ticks, twice in each
    const float nudge[2] = {1, -0.5f};
    uint8_t knock = 1;
    const purr_unreal_named moved[] = {{"nudge", {.data = nudge, .size = 8}}, {"knock", {.data = &knock, .size = 1}}};
    bool taken = true;
    for (int i = 0; i < 40; i++) {
        taken &= purr->set_input(m, "Controls", moved, 2, false, why, sizeof why) == PURR_UNREAL_INPUT_SET;
        knock = 0;
        if (i % 2) purr->frame(m, 1.0f / 144.0f, 1280, 720, NULL);
    }
    for (int i = 0; i < 20; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(taken && added_up(purr, m, 40, -20, 1), "what adds up is in one tick, all of it");
    knock = 1;
    check(purr->set_input(m, "Controls", moved, 2, true, why, sizeof why) == PURR_UNREAL_INPUT_SET, "one that waited for the match is set");
    for (int i = 0; i < 10; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(added_up(purr, m, 40, -20, 1), "without what moved before the match was there");
}

// Hold one real packet fixed. Compare the old per-entity component tests with walking the
// component section directly. Neither includes Unreal's TMap or spawning and placing Actors.
static int batches(const purr_unreal_api *api, const char *folder)
{
    char why[1024] = "";
    purr_unreal_match *m = api->open(folder, "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    if (!m) return printf("FAIL opening the batch game: %s\n", why), 1;
    api->request(m, PURR_UNREAL_START, NULL, 0);
    for (int i = 0; i < 30; i++) api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    const uint32_t n = api->entity_count(m);
    purr_unreal_rows column = {0};
    check(purr_unreal_column(api, m, "Shot", "number", 4, &column) && column.count == 10000, "10,000 data-only shots");
    uint32_t *expected = calloc(n, sizeof *expected);
    if (!expected || failed) {
        free(expected);
        api->close(m);
        return 1;
    }
    const char *names[] = {"Shot", "VisibleUnit", "Missing"};
    for (size_t t = 0; t < 3; t++) {
        const char *name = names[t];
        double scan[31], direct[31];
        bool same = true;
        uint32_t found = 0;
        for (int rep = -3; rep < 31; rep++) {
            double start = micros();
            found = 0;
            for (uint32_t r = 0; r < n; r++) {
                purr_unreal_entity e;
                if (api->entity(m, r, &e) && !e.local && api->has(m, r, name)) expected[found++] = r;
            }
            const double mid = micros();
            purr_unreal_rows section = {0};
            uint32_t count = 0;
            if (api->rows(m, api->type(m, name), &section)) {
                uint32_t previous = 0;
                for (uint32_t k = 0; k < section.count; k++) {
                    uint32_t r;
                    memcpy(&r, section.rows + (size_t)k * sizeof r, sizeof r);
                    if (k && r <= previous) same = false; // This fixture must take FindAll's ordered path
                    previous = r;
                }
                for (uint32_t k = 0; k < section.count; k++) {
                    uint32_t r;
                    memcpy(&r, section.rows + (size_t)k * sizeof r, sizeof r);
                    purr_unreal_entity e;
                    if (!api->entity(m, r, &e) || e.local) continue;
                    if (count >= found || expected[count] != r) same = false;
                    count++;
                }
            }
            const double end = micros();
            if (found != count) same = false;
            if (rep >= 0) {
                scan[rep] = mid - start;
                direct[rep] = end - mid;
            }
        }
        check(same && found == (t == 0 ? 10000u : t == 1 ? 100u : 0u), "matching entities in packet order");
        qsort(scan, 31, sizeof *scan, compare_times);
        qsort(direct, 31, sizeof *direct, compare_times);
        printf("bridge %s (%u of %u), median us: scan %.2f, section %.2f\n", name, found, n, scan[15], direct[15]);
    }
    free(expected);
    api->close(m);
    return failed ? 1 : 0;
}

// What the match came to, as a winner screen reads it: while the match runs, and still in the frames after its last tick.
// `late`: first read once it's over
static void result(const purr_unreal_api *api, const char *folder, const bool late)
{
    char why[1024] = "";
    purr_unreal_match *m = api->open(folder, "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    check(m != NULL, late ? "another match of it" : "the game whose match ends");
    if (!m) {
        printf("     %s\n", why);
        return;
    }
    api->request(m, PURR_UNREAL_START, NULL, 0);
    int first = -1, last = -1;
    purr_unreal_status s = {0};
    for (int i = 0; i < 240; i++) {
        api->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
        api->log(m, said, NULL);
        api->status(m, &s);
        if (late && !s.disconnects) continue;
        const uint32_t type = api->type(m, "Race");
        const uint8_t *value = NULL;
        uint32_t size = 0;
        purr_unreal_field f;
        last = -1;
        if (type != PURR_UNREAL_NONE && api->field(m, type, "result", &f) && api->singleton(m, type, &value, &size) && f.offset + 4 <= size)
            memcpy(&last, value + f.offset, sizeof last);
        if (first < 0) first = last;
    }
    const uint8_t *none = NULL;
    uint32_t size = 0;
    check(!api->singleton(m, PURR_UNREAL_NONE, &none, &size) && !none && !api->singleton(m, api->type(m, "Runner"), &none, &size),
          "a type that is no singleton has no value");
    printf("     %d laps when first read, %d when last\n", first, last);
    check(s.disconnects == 1 && (late ? first == 61 : first >= 0 && first < 30), late ? "what it came to is there when first asked after" : "the match says what it came to so far, and ends");
    check(last == 61, "what its last tick made of it stays once it's over");
    api->close(m);
}

int main(const int argc, char **argv)
{
    if (argc != 3 && argc != 4 && argc != 6) return 2;
    const purr_unreal_api *purr = load_bridge(argv[1]);
    if (!purr) return 1;
    if (argc == 6 && (!strcmp(argv[3], "host") || !strcmp(argv[3], "guest"))) return address(purr, argv);
    if (argc == 6 && !strcmp(argv[3], "join")) return join(purr, argv);
    if (argc == 6) return !strcmp(argv[3], "level") || !strncmp(argv[3], "follow", 6) ? levels(purr, argv) : rooms(purr, argv);
    if (argc == 4 && !strcmp(argv[3], "batches")) return batches(purr, argv[2]);
    if (argc == 4 && !strcmp(argv[3], "result")) {
        result(purr, argv[2], false);
        result(purr, argv[2], true);
        return failed ? 1 : 0;
    }
    if (argc == 4) return desync(purr, argv);

    char why[1024] = "";
    uint8_t hash[32];
    purr->sha256("abc", 3, hash);
    check(hash[0] == 0xba && hash[1] == 0x78 && hash[31] == 0xad, "a SHA-256 is FIPS 180's");
    purr_unreal_get *own = purr->get_open("{\"archives\":[]}", "0.42.0", 0);
    uint64_t got = 0, all = 0;
    check(purr->get_read(own, &got, &all, why, sizeof why) == PURR_UNREAL_GET_NONE, "a checkout's plugin names no purr");
    purr->get_other(own, "PURR", "/old/purr", "purr 0.41.0\n", why, sizeof why);
    check(strstr(why, "PURR names /old/purr (purr 0.41.0), but the plugin needs purr 0.42.0"), "a purr of another version is said to be");
    purr->get_other(own, NULL, "/old/purr", NULL, why, sizeof why);
    check(strstr(why, "Purr Path names /old/purr, which isn't there"), "and one that isn't there");
    purr->get_close(own);
    check(!purr->open("no such folder", "", PURR_UNREAL_PLAYER, "", "", why, sizeof why) && strstr(why, "isn't built") && strstr(why, "Build it"),
          "a folder with no game is refused, saying to build it");
    purr_unreal_match *m = purr->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    check(m != NULL, "the game starts");
    if (!m) {
        printf("     %s\n", why);
        return 1;
    }
    check(!purr->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why) && strstr(why, "already running"), "a second at once is refused");

    bool shown = purr->request(m, PURR_UNREAL_START, NULL, 0) != 0;
    for (int i = 0; i < 130; i++) {
        shown = purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL) && shown;
        purr->log(m, said, NULL);
    }
    check(shown, "every frame is read");
    purr_unreal_status s;
    purr->status(m, &s);
    const char *help = purr->console(m, "help", 0);
    check(help && strstr(help, "entities"), "the dev build offers match inspection");
    check(s.in_match && s.predicted_tick >= 120, "the match runs its ticks");
    uint32_t who[4] = {0};
    check(purr->players(m, who, 4) == 1 && s.player && who[0] == s.player, "and says who is in it");
    uint32_t cart = PURR_UNREAL_NONE, rider = PURR_UNREAL_NONE;
    int ticks = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) {
        if (purr->read(m, i, "Cart", "ticks", &ticks, sizeof ticks)) cart = i;
        if (purr->has(m, i, "Rider")) rider = i;
    }
    check(cart != rider && purr->has(m, cart, "Cart") && !purr->has(m, cart, "Rider") && !purr->has(m, cart, "Nothing"),
          "a component is had by its entity alone, one with no fields too");
    check(cart != PURR_UNREAL_NONE && rider != PURR_UNREAL_NONE && ticks >= 120, "the cart and its rider are shown");
    purr_unreal_rows poses;
    uint32_t pose_rows[2] = {PURR_UNREAL_NONE, PURR_UNREAL_NONE};
    if (purr->rows(m, purr->type(m, "Transform"), &poses) && poses.count == 2)
        memcpy(pose_rows, poses.rows, sizeof pose_rows);
    check(pose_rows[0] == cart && pose_rows[1] == rider, "the editor fixture selects both transforms in entity order");
    float at[3] = {0};
    check(purr->read(m, cart, "Transform", "localPosition", at, sizeof at) && fabsf(at[0] - (float)ticks / 60.0f) < 0.05f &&
              at[1] == 2.0f, "the cart is where its ticks took it");
    purr_unreal_entity e;
    check(purr->entity(m, rider, &e) && e.parent == cart && !e.local, "the rider is under the cart");
    float turned[4], sized[3];
    purr_unreal_place stands;
    check(purr->find(m, e.birth, e.lineage) == rider && purr->find(m, e.birth, e.lineage + 1) == PURR_UNREAL_NONE, "an entity's row is found by which it is");
    check(purr->place(m, rider, &stands) && stands.parent == cart && stands.position[0] == 3 && purr->place(m, cart, &stands) &&
              purr->read(m, cart, "Transform", "localRotation", turned, sizeof turned) && purr->read(m, cart, "Transform", "localScale", sized, sizeof sized) &&
              memcmp(stands.position, at, sizeof at) == 0 && memcmp(stands.rotation, turned, sizeof turned) == 0 && memcmp(stands.scale, sized, sizeof sized) == 0,
          "and its place whole");
    check(!purr->read(m, cart, "Transform", "localPosition", at, 4), "a field read as another size is refused");
    check(!purr->read(m, cart, "Cart", "nothing", at, 4) && !purr->read(m, cart, "Nothing", "ticks", &ticks, 4) &&
              !purr->read(m, rider, "Cart", "ticks", &ticks, 4) && !purr->entity(m, 100000, &e) && !purr->place(m, 100000, &stands) &&
              !purr->has(m, PURR_UNREAL_NONE, "Cart"),
          "what isn't there is refused");
    check(logged == 1 && problems == 0, "the game's log is heard once, and no problem");

    // Maps and sets: how many, 0, the keys side by side to 8 bytes, then the values
    const uint32_t trip = purr->type(m, "Trip");
    purr_unreal_field has = {0};
    purr_unreal_rows trips = {0};
    check(purr->rows(m, trip, &trips) && trips.count == 1, "the trip is shown");
    const uint32_t looks = purr->type(m, "Trip.local");
    purr_unreal_rows looked = {0};
    purr_unreal_field frames = {0};
    const uint8_t *counted = NULL;
    uint32_t counted_size = 0, first = 0, row_of[2] = {1, 2};
    check(looks != PURR_UNREAL_NONE && looks != trip && purr->field(m, looks, "frames", &frames) && frames.element_size == 4 &&
          !purr->field(m, trip, "frames", &frames), "what's local of a component is a type of its own");
    if (purr->rows(m, looks, &looked) && looked.count == 1 && looked.values) {
        memcpy(&row_of[0], trips.rows, 4);
        memcpy(&row_of[1], looked.rows, 4);
        if (purr->bytes(m, looked.values + frames.offset, &counted, &counted_size) && counted_size >= 8) memcpy(&first, counted, 4);
    }
    check(row_of[0] == row_of[1] && first == 40, "...and its rows are shown by it");
    check(purr->type(m, "Cart.local") == PURR_UNREAL_NONE && purr->type(m, ".local") == PURR_UNREAL_NONE, "a component with nothing local has no such type");
    const uint8_t *map = NULL;
    uint32_t bytes_in = 0;
    check(purr->field(m, trip, "stops", &has) && has.key_size == 8 && has.element_size == 16, "a map of text to structs says what each takes");
    check(trips.count && purr->bytes(m, trips.values + has.offset, &map, &bytes_in) && bytes_in == 8 + 2 * 8 + 2 * 16 && map[0] == 2, "and has both");
    if (bytes_in == 8 + 2 * 8 + 2 * 16) {
        const uint8_t *name = NULL;
        uint32_t letters = 0;
        check(purr->bytes(m, map + 8 + 8, &name, &letters) && letters == 4 && memcmp(name, "mill", 4) == 0 && map[8 + 16 + 16] == 9, "in the order they came");
    }
    check(purr->field(m, trip, "worn", &has) && has.key_size == 4 && has.element_size == 1 && trips.count &&
              purr->bytes(m, trips.values + has.offset, &map, &bytes_in) && bytes_in == 8 + 8 + 2 && map[0] == 2 && map[8] == 1 && map[16] == 7 && map[17] == 6,
          "an enum's key is four bytes, and one written twice keeps its place and its last value");
    check(purr->field(m, trip, "riders", &has) && has.key_size == 16 && has.element_size == 12, "an entity's is sixteen");
    check(purr->field(m, trip, "seen", &has) && has.key_size == 1 && has.element_size == 0 && trips.count &&
              purr->bytes(m, trips.values + has.offset, &map, &bytes_in) && bytes_in == 8 + 8 && map[0] == 2 && map[8] == 3 && map[9] == 1, "a set has keys alone");
    check(purr->field(m, trip, "none", &has) && has.key_size == 4 && trips.count && (!purr->bytes(m, trips.values + has.offset, &map, &bytes_in) || !bytes_in), "and an empty one no bytes");
    check(purr->field(m, trip, "grips", &has) && has.key_size == 1 && has.element_size == 4 && trips.count &&
              purr->bytes(m, trips.values + has.offset, &map, &bytes_in) && bytes_in == 8 + 8 + 8 && map[8] == 200 && map[9] == 0 && map[16] == 5,
          "an enum's kept in a byte is one byte");
    check(purr->field(m, trip, "reaches", &has) && has.key_size == 2 && trips.count &&
              purr->bytes(m, trips.values + has.offset, &map, &bytes_in) && bytes_in == 8 + 8 && map[8] == (40000 & 255) && map[9] == 40000 >> 8,
          "and in a ushort two");

    if (help) {
        check(strstr(help, "SetSpeed") != NULL, "the menu names the dev command");
        check(!*purr->console(m, "ACart.SetFov float Value", 11), "register a local UFunction");
        check(!strcmp(purr->console(m, "SetFov 30*2", 6), "~ACart.SetFov\n60"), "the host runs a local command");
        check(!strcmp(purr->console(m, "SetSpeed f", 2), "SetSpeed Front "), "the console completes an enum");
        check(!strcmp(purr->console(m, "SetSpeed Front 1,2,3 t", 2), "SetSpeed Front 1,2,3 true "), "it completes a bool");
        check(strstr(purr->console(m, "SetSpeed Left 1,2,3 true", 0), "wheel") != NULL, "an unknown wheel is refused");
        check(strstr(purr->console(m, "SetSpeed Front 1,2,nan true", 0), "speed") != NULL, "a nonfinite lane is refused");
        check(strstr(purr->console(m, "Cart_SetSpeed Front 1,4/2,(1+2) true", 0), "Sent") != NULL, "the bridge sends a typed command");
    }

    // Every device, held for 10 frames, a tap of a key and of a finger within one, then nothing
    purr_unreal_input in = {0};
    const int w = purr->key("w");
    check(w >= 0 && w < 128 && purr->key("numpadPeriod") > w && purr->key("nothing") == -1, "keys are found by their names");
    for (int i = 0; i < 30 && w >= 0; i++) {
        memset(&in, 0, sizeof in);
        in.gamepad = in.touchscreen = in.mouse_locked = 1;
        if (i < 10) {
            in.keys[w / 8] |= (uint8_t)(1u << w % 8);
            in.mouse_buttons = 1;
            in.gamepad_buttons = 1;
            in.left_x = 0.5f;
            in.left_y = 0.75f;
            in.moved_x = 2;
            in.wheel_y = 1;
        }
        if (i == 20) in.touches[3] = (purr_unreal_touch){.began = 1, .ended = 1, .x = 40, .y = 50};
        if (i == 25) {
            in.text_count = 3;
            in.text[0] = 'h';
            in.text[1] = 0xE9;    // é
            in.text[2] = 0x1F600; // Past the Basic Multilingual Plane
        }
        shown = purr->frame(m, 1.0f / 60.0f, 1280, 720, &in) && shown;
        purr->log(m, said, NULL);
    }
    // A key pressed and let go in each of 10 frames, a tick or two each, and none said to be held
    const int d = purr->key("d");
    memset(&in, 0, sizeof in);
    if (d >= 0) in.keys_pressed[d / 8] |= (uint8_t)(1u << d % 8);
    for (int i = 0; i < 20; i++) {
        if (i == 10) memset(&in, 0, sizeof in);
        shown = purr->frame(m, 1.5f / 60.0f, 1280, 720, &in) && shown;
        purr->log(m, said, NULL);
    }
    printf("     \"%s\"\n", typed);
    check(strcmp(typed, "typed h\xC3\xA9\xF0\x9F\x98\x80") == 0, "what's typed reaches the game's views, as typed");
    int going = 0, clicks = 0, souths = 0, taps = 0, dashes = 0;
    float stick[2] = {0}, pointed[2] = {0}, scrolled = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++) {
        if (!purr->has(m, i, "Hand")) continue;
        purr->read(m, i, "Hand", "going", &going, 4);
        purr->read(m, i, "Hand", "clicks", &clicks, 4);
        purr->read(m, i, "Hand", "souths", &souths, 4);
        purr->read(m, i, "Hand", "taps", &taps, 4);
        purr->read(m, i, "Hand", "dashes", &dashes, 4);
        purr->read(m, i, "Hand", "stick", stick, 8);
        purr->read(m, i, "Hand", "pointed", pointed, 8);
        purr->read(m, i, "Hand", "scrolled", &scrolled, 4);
        check(purr->entity(m, i, &e) && e.mine, "the hand is this machine's player's");
    }
    printf("     going %d clicks %d souths %d taps %d stick %g %g pointed %g %g scrolled %g\n", going, clicks, souths, taps,
           (double)stick[0], (double)stick[1], (double)pointed[0], (double)pointed[1], (double)scrolled);
    check(going >= 9 && going <= 11, "a held key is held for its ticks");
    check(clicks >= 9 && clicks <= 11 && souths >= 9 && souths <= 11, "a mouse's and a gamepad's button too");
    check(fabsf(stick[0] - 0.5f) < 0.01f && fabsf(stick[1] - 0.75f) < 0.01f, "a stick pushed up is up");
    check(fabsf(pointed[0] - 20) < 0.5f && fabsf(scrolled - 10) < 0.5f, "the mouse's movement and scroll add up");
    check(taps >= 1 && taps <= 2, "a tap within a frame isn't lost");
    printf("     dashes %d\n", dashes);
    check(dashes == 10, "nor is a key's, and each of ten in ten frames is one");
    check(shown, "every frame with input is read");
    own_input(purr, m);
    float speed[3] = {0};
    check(purr->read(m, cart, "Cart", "speed", speed, sizeof speed) && speed[0] == 1 && speed[1] == 2 && speed[2] == 3,
          "the console command carried the enum, vector and bool to the match");

    sent_whole(purr, m, cart);
    profiled(purr, m);

    // Time travel
    purr_unreal_travel t;
    purr->travel(m, &t);
    check(t.state == PURR_UNREAL_TRAVEL_OFF && !purr->pause(m, true), "nothing is kept until it's asked for");
    purr->keep(m, 10);
    for (int i = 0; i < 60; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(purr->pause(m, true), "a match that keeps its ticks pauses");
    for (int i = 0; i < 10; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    purr->travel(m, &t);
    const uint32_t last = t.last;
    check(t.state == PURR_UNREAL_TRAVEL_PAUSED && t.shown == last && t.last - t.first >= 50, "and stays at its latest tick");
    check(purr->show(m, last - 20) && purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL), "an earlier one is shown");
    const int then = cart_ticks(purr, m);
    check(purr->step(m) && purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL) && cart_ticks(purr, m) == then + 1, "and the one after it");
    uint32_t size = 0;
    const uint8_t *bytes = purr->recording(m, &size);
    uint8_t *kept = bytes ? malloc(size) : NULL;
    if (kept) memcpy(kept, bytes, size);
    check(purr->go_on(m) && purr->pause(m, false), "the match goes on from there");
    for (int i = 0; i < 5; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    const int now = cart_ticks(purr, m);
    check(now > then && now < then + 12, "with the later ticks let go");
    uint64_t birth = 0, lineage = 0;
    for (uint32_t i = 0; i < purr->entity_count(m); i++)
        if (purr->has(m, i, "Cart") && purr->entity(m, i, &e)) birth = e.birth, lineage = e.lineage;
    purr_unreal_field f;
    const uint32_t cart_type = purr->type(m, "Cart");
    purr_unreal_rows tick_column = {0};
    int from_column = 0;
    if (purr_unreal_column(purr, m, "Cart", "ticks", 4, &tick_column) && tick_column.count == 1)
        memcpy(&from_column, tick_column.values, sizeof from_column);
    check(from_column == now, "a column across all carts agrees with reading one entity");
    check(!purr_unreal_column(purr, m, "Cart", "ticks", 8, &tick_column) &&
          !purr_unreal_column(purr, m, "Cart", "missing", 4, &tick_column), "a wrong type size or missing field refuses the batch");
    const int set = 9000;
    check(purr->field(m, cart_type, "ticks", &f) && purr->change(m, cart_type, f.offset, birth, lineage, &set, 4), "a field is changed");
    for (int i = 0; i < 3; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(cart_ticks(purr, m) >= 9000, "and the match goes on with it");
    check(!purr->change(m, cart_type, f.offset, birth, lineage, &set, 2), "one of another size isn't");
    check(kept && purr->replay(m, kept, size) && purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL), "a recording is shown");
    purr->travel(m, &t);
    check(t.state == PURR_UNREAL_TRAVEL_REPLAY && purr->show(m, t.last) && purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL), "to its last tick");
    purr->travel(m, &t);
    check(t.checked == last && !t.differs, "each the same as it was");
    purr->replay_end(m);
    check(!purr->replay(m, (const uint8_t *)"no", 2), "what isn't a recording isn't");
    purr->travel(m, &t);
    check(t.refused[0] != 0 && strncmp(purr->words(m, PURR_UNREAL_WORDS_TRAVEL_NOTE), "The recording wasn't shown: ", 28) == 0, "and why is said");
    free(kept);

    // The match saved, and gone on from
    purr_unreal_checkpoint told;
    purr->pause(m, false);
    for (int i = 0; i < 5; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL); // The match's again, not the recording's
    const int saved = cart_ticks(purr, m);
    bytes = purr->checkpoint_save(m, &size, &told);
    kept = bytes ? malloc(size) : NULL;
    if (kept) memcpy(kept, bytes, size);
    check(kept && strstr(told.said, "Saved") && told.tick > 0, "a match is saved");
    for (int i = 0; i < 40; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(cart_ticks(purr, m) >= saved + 30, "goes on");
    check(kept && purr->checkpoint_load(m, kept, size, &told) && strstr(told.said, "Loaded") && !told.converted && !told.lost[0], "and is loaded");
    for (int i = 0; i < 5; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
    check(cart_ticks(purr, m) >= saved && cart_ticks(purr, m) < saved + 12, "as it was saved");
    check(!purr->checkpoint_load(m, (const uint8_t *)"no", 2, &told) && told.said[0], "what isn't a checkpoint isn't, and why is said");
    free(kept);
    purr->close(m);
    m = purr->open(argv[2], "", PURR_UNREAL_PLAYER, "", "", why, sizeof why);
    check(m != NULL, "it starts again after it's closed");
    if (m) {
        check(purr->request(m, PURR_UNREAL_START, NULL, 0), "a match of its own can be asked for at once");
        const float turn = 12;
        const purr_unreal_named one = {"turn", {.data = &turn, .size = 4}};
        check(purr->set_input(m, "Controls", &one, 1, false, why, sizeof why) == PURR_UNREAL_INPUT_SET, "its input can be set before its first frame");
        float turned = 0;
        for (int i = 0; i < 10; i++) purr->frame(m, 1.0f / 60.0f, 1280, 720, NULL);
        for (uint32_t i = 0; i < purr->entity_count(m); i++) purr->read(m, i, "Hand", "turn", &turned, 4);
        check(turned == 12, "which its ticks have");
    }
    purr->close(m);
    return failed ? 1 : 0;
}
