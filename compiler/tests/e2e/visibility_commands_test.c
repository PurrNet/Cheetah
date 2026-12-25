#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Which players run a command themselves in a match that hides state (visibility_commands.purr), in made-up time over a
// loopback network. Each command carries words of its own: a player who runs it was sent them and had nothing put
// right after, and one who doesn't was never sent them, and has what it did of what they see.

#define PLAYERS 3
#define SIZE_BIG 40000 // An upload's bytes: sent ahead of the tick that has it, in chunks

typedef struct machine {
    purr_client *client;
    purr_local local;
    purr_event_log log;
    purr_views views;
    purr_transport inner;
    uint8_t *got;                 // What it was sent since the last command
    size_t got_size, got_room;
    uint32_t repairs;
} machine;

static machine m[PLAYERS];
static purr_loopback *net;
static purr_server *server;
static double now;

static void tap_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    machine *me = self;
    me->inner.send(me->inner.self, to, data, size);
}
static uint32_t tap_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    machine *me = self;
    const uint32_t size = me->inner.receive(me->inner.self, from, data, capacity);
    if (!size) return 0;
    while (me->got_size + size > me->got_room) {
        me->got_room = me->got_room ? me->got_room * 2u : 65536u;
        me->got = realloc(me->got, me->got_room);
        if (!me->got) abort();
    }
    memcpy(me->got + me->got_size, data, size);
    me->got_size += size;
    return size;
}
static void tap_close(void *self)
{
    machine *me = self;
    if (me->inner.close) me->inner.close(me->inner.self);
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    (void)input;
}

static void join(const int i)
{
    m[i].log.taken = true;
    purr_local_init(&m[i].local);
    m[i].inner = purr_loopback_endpoint(net, (uint32_t)i + 2u);
    const purr_transport tap = {.self = &m[i], .send = tap_send, .receive = tap_receive, .close = tap_close};
    m[i].client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = tap,
        .server = purr_loopback_address(1), .sample = sample, .lead = 2, .events = &m[i].log}, now);
    PURR_REQUIRE(m[i].client);
}

static void run(const double seconds)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < PLAYERS; i++) if (m[i].client) purr_client_update(m[i].client, now);
        purr_server_update(server, now);
        for (int i = 0; i < PLAYERS; i++) {
            if (!m[i].client) continue;
            const purr_client_status status = purr_client_status_of(m[i].client);
            purr_local_set_session(&m[i].local, status.state, status.player, 0, false, false, "");
            const purr_view_worlds view = purr_client_view(m[i].client);
            purr_local_events(&m[i].local, &m[i].log);
            if (view.current) purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous,
                view.verified_alpha, &m[i].local, &m[i].views);
            uint32_t size = 0;
            const uint32_t channels[] = {0u, 1u, PURR_COMMAND_UNORDERED};
            for (int k = 0; k < 3; k++) {
                for (const uint8_t *bytes; status.state == PURR_SESSION_CONNECTED
                         && (bytes = purr_local_command(&m[i].local, channels[k], &size)) != NULL;) {
                    PURR_CHECK(purr_client_send_command(m[i].client, bytes, size));
                    purr_local_command_sent(&m[i].local, channels[k]);
                }
            }
        }
    }
}

static void open_match(const purr_net_conditions conditions, const int players)
{
    memset(m, 0, sizeof m);
    now = 0.0;
    net = purr_loopback_create(77);
    purr_loopback_set_conditions(net, conditions);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, now);
    PURR_REQUIRE(server);
    for (int i = 0; i < players; i++) {
        join(i);
        run(0.25); // (One by one, so each has the number of its place)
    }
    run(1.5);
    for (int i = 0; i < players; i++) {
        const purr_client_status status = purr_client_status_of(m[i].client);
        PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && purr_player_index(status.player) == i);
    }
}

static void close_match(void)
{
    for (int i = 0; i < PLAYERS; i++) {
        if (!m[i].client) continue;
        const purr_client_status status = purr_client_status_of(m[i].client);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        purr_client_destroy(m[i].client);
        purr_event_log_free(&m[i].log);
        purr_local_free(&m[i].local);
        free(m[i].got);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static bool was_sent(const machine *me, const void *what, const size_t size)
{
    for (size_t i = 0; i + size <= me->got_size; i++) {
        if (me->got[i] == *(const uint8_t *)what && !memcmp(me->got + i, what, size)) return true;
    }
    return false;
}

// What the server's world and a player's have of a piece
static int32_t body_of(const purr_world *w, const purr_entity e)
{
    return purr_entity_alive(&w->entities, e) && purr_has_Body(w, e) ? purr_get_Body(w, e).value : -1;
}

typedef struct asked {
    const char *name;
    int32_t ask;
    int sender;
    uint32_t run;    // A bit each player who runs it
    uint32_t put;    // ...and who has something put right after: what it did there, of what they see
    uint32_t pushed, cracked, rang; // ...and who hears each event of it, once
    int32_t size;    // Of an upload's bytes
} asked;

static uint32_t failures;

static void check_world(const asked *a, const int i)
{
    const purr_world *w = purr_client_verified_world(m[i].client), *all = purr_server_world(server);
    PURR_REQUIRE(w && all);
    // (Each player's names for the pieces are the match's: null for one it can't see)
    const purr_entity pieces[] = {all->Pieces.open, all->Pieces.chest, all->Pieces.plain};
    for (int k = 0; k < 3; k++) {
        if (body_of(w, pieces[k]) != body_of(all, pieces[k])) {
            printf("    %s: player %d has %d of piece %d, and the match %d\n", a->name, i, body_of(w, pieces[k]), k, body_of(all, pieces[k]));
            failures++;
        }
    }
    const bool sees_buried = i != 1;
    if (body_of(w, all->Pieces.buried) != (sees_buried ? body_of(all, all->Pieces.buried) : -1)) {
        printf("    %s: player %d has %d of what's buried\n", a->name, i, body_of(w, all->Pieces.buried));
        failures++;
    }
    if (purr_has_Vault(w, all->Pieces.chest) != (i == 0)) {
        printf("    %s: player %d and the chest's Vault\n", a->name, i);
        failures++;
    }
    if (memcmp(&w->Tally, &all->Tally, sizeof w->Tally)) {
        printf("    %s: player %d's Tally isn't the match's\n", a->name, i);
        failures++;
    }
}

// Asks it and checks who ran it. `exact`: on a network that loses nothing, where the only repairs are a command's
static void ask(const asked *a, const int number, const int players, const bool exact)
{
    char words[64];
    snprintf(words, sizeof words, "%s-words-%04d", a->name, number * 7919 % 10000);
    uint8_t bytes[24];
    for (int i = 0; i < 24; i++) bytes[i] = (uint8_t)(i * 7 + a->size);
    int32_t pushed[PLAYERS], cracked[PLAYERS], rang[PLAYERS];
    for (int i = 0; i < players; i++) {
        m[i].got_size = 0;
        m[i].repairs = purr_client_status_of(m[i].client).repairs;
        pushed[i] = m[i].local.Heard.pushed;
        cracked[i] = m[i].local.Heard.cracked;
        rang[i] = m[i].local.Heard.rang;
    }
    purr_text_use(&m[a->sender].local.heap, NULL);
    purr_text_set(&m[a->sender].local.UI.words, purr_str_from_cstr(words), PURR_IN_LOCAL);
    m[a->sender].local.UI.size = a->size;
    m[a->sender].local.UI.ask = a->ask;
    const uint32_t channel = a->ask == Ask_Ping ? PURR_COMMAND_UNORDERED : a->ask >= Ask_Upload ? 1u : 0u;
    const purr_player_id sender = purr_player_from_index(a->sender);
    const uint32_t before = purr_game_api.command_sequence(purr_server_world(server), sender, channel);
    for (int i = 0; i < 600 && purr_game_api.command_sequence(purr_server_world(server), sender, channel) == before; i++) run(1.0 / 60.0);
    PURR_REQUIRE(purr_game_api.command_sequence(purr_server_world(server), sender, channel) == before + 1u);
    run(exact ? 1.0 : 3.0);
    for (int i = 0; i < players; i++) {
        const bool runs = a->run >> i & 1u, put = a->put >> i & 1u;
        const uint32_t repairs = purr_client_status_of(m[i].client).repairs - m[i].repairs;
        // (An upload's own sender has its bytes, and isn't sent them back; Ping says nothing but a number)
        const bool tells = a->ask != Ask_Ping && !(a->size && i == a->sender);
        const bool sent = a->size ? was_sent(&m[i], bytes, sizeof bytes) : was_sent(&m[i], words, strlen(words));
        if ((tells || !runs) && sent != (runs && tells)) {
            printf("    %s: player %d was %ssent what it says\n", a->name, i, sent ? "" : "not ");
            failures++;
        }
        if (exact && (repairs != 0u) != put) {
            printf("    %s: player %d took %u repairs\n", a->name, i, repairs);
            failures++;
        }
        const int32_t heard[3] = {m[i].local.Heard.pushed - pushed[i], m[i].local.Heard.cracked - cracked[i], m[i].local.Heard.rang - rang[i]};
        const uint32_t hears[3] = {a->pushed, a->cracked, a->rang};
        for (int k = 0; k < 3; k++) {
            if (heard[k] == (int32_t)(hears[k] >> i & 1u)) continue;
            printf("    %s: player %d heard event %d %d times\n", a->name, i, k, heard[k]);
            failures++;
        }
        check_world(a, i);
    }
}

enum { P0 = 1, P1 = 2, P2 = 4, ALL = 7 };

static const asked every[] = {
    {"Push", Ask_Push, 1, ALL, 0, .pushed = ALL},
    {"PushBuried", Ask_PushBuried, 2, P0 | P2, 0, .pushed = P0 | P2},
    {"Fill", Ask_Fill, 2, P0, P1 | P2, .size = 0},                 // They see the chest's Body, not its Vault
    {"FillPlain", Ask_FillPlain, 1, ALL, 0, .size = 0},            // ...and all of a chest that hides nothing
    {"Tell", Ask_Tell, 0, ALL, 0, .rang = ALL},
    {"Point", Ask_Point, 1, ALL, 0, .size = 0},
    {"PointBuried", Ask_PointBuried, 0, P0 | P2, P1, .size = 0},   // Named, and hidden from player 1
    {"Move", Ask_Move, 1, P0, P1 | P2, .size = 0},                 // Between two Vaults, one hidden
    {"MovePlain", Ask_MovePlain, 2, ALL, 0, .size = 0},
    {"Skim", Ask_Skim, 0, 0, ALL, .size = 0},                      // Of every Vault there is: nobody is known to have them all
    {"Reach", Ask_Reach, 1, P0, P1 | P2, .size = 0},               // Through a function it calls
    {"ReachPlain", Ask_ReachPlain, 0, ALL, 0, .size = 0},
    {"Whisper", Ask_Whisper, 1, 0, ALL, .rang = ALL},   // [Secret], with nothing hidden in it
    {"Whisper", Ask_Whisper, 1, 0, ALL, .rang = ALL},   // (Its sender's next: the one before was counted in its world)
    {"Bury", Ask_Bury, 0, 0, ALL, .size = 0},
    {"Crack", Ask_Crack, 2, P0 | P2, P1, .cracked = P0 | P2}, // Player 1 sees the Tally of it alone
    {"Make", Ask_Make, 1, ALL, 0, .size = 0},
    {"MakeHidden", Ask_MakeHidden, 0, 0, ALL, .size = 0},
    {"MakeTrap", Ask_MakeTrap, 2, 0, ALL, .size = 0},
    {"Ping", Ask_Ping, 1, ALL, 0, .size = 5},
    {"Upload", Ask_Upload, 0, ALL, 0, .size = SIZE_BIG},
    {"UploadBuried", Ask_UploadBuried, 0, P0 | P2, P1, .size = SIZE_BIG + 1},
    {"Deposit", Ask_Deposit, 1, 0, ALL, .size = SIZE_BIG + 2},
    {"Upload", Ask_Upload, 1, ALL, 0, .size = SIZE_BIG + 3},
    {"Push", Ask_Push, 0, ALL, 0, .pushed = ALL},
};

#define COUNT ((int)(sizeof every / sizeof every[0]))

PURR_TEST(visibility_commands_run_where_what_they_are_about_is_seen)
{
    failures = 0;
    open_match((purr_net_conditions){.latency = 0.03, .jitter = 0.004}, PLAYERS);
    for (int i = 0; i < COUNT; i++) ask(&every[i], i, PLAYERS, true);
    PURR_CHECK(failures == 0);
    close_match();
}

// ...the same on a network that loses datagrams: each player has the same after, and heard each event once
PURR_TEST(visibility_commands_on_a_network_that_loses_datagrams)
{
    failures = 0;
    open_match((purr_net_conditions){.latency = 0.05, .jitter = 0.02, .loss = 0.08}, PLAYERS);
    for (int i = 0; i < COUNT; i++) ask(&every[i], i, PLAYERS, false);
    PURR_CHECK(failures == 0);
    close_match();
}

// One who joins after others' commands has none of their sequences, and runs the next itself
PURR_TEST(visibility_commands_of_others_run_on_a_machine_that_joined_after_some)
{
    failures = 0;
    open_match((purr_net_conditions){.latency = 0.03}, 2);
    const asked before = {"Before", Ask_Push, 1, P0 | P1, 0, .pushed = P0 | P1};
    for (int i = 0; i < 3; i++) ask(&before, i, 2, true);
    join(2);
    run(2.0);
    PURR_REQUIRE(purr_client_status_of(m[2].client).state == PURR_SESSION_CONNECTED);
    const asked after[] = {
        {"After", Ask_Push, 1, ALL, 0, .pushed = ALL},
        {"Theirs", Ask_Push, 2, ALL, 0, .pushed = ALL},
        {"Hidden", Ask_PushBuried, 0, P0 | P2, 0, .pushed = P0 | P2},
        {"Big", Ask_Upload, 1, ALL, 0, .size = SIZE_BIG + 9},
    };
    for (int i = 0; i < 4; i++) ask(&after[i], i + 3, PLAYERS, true);
    PURR_CHECK(failures == 0);
    close_match();
}
