// What a session's host does with the parts of a game's network (purr/network.h)
// the UDP example has none of: host migration (`place`, `migrate`,
// `migrated`), `failed` and `update`. Three players of migrate.purr in this
// program, each as a host runs one (network_players.h), on a network that is
// this program's memory: an end is a queue of datagrams, an address an end's
// number, and the text a match is joined by "wire" and its host's. Who hosts
// a match next is the network's to say, and here the test's.
//
// Time is made up, a 60th of a second a frame, so the seconds a host has to
// be found are counted, not waited.

#include <stdlib.h>

#include "game.h"
#include "purr/network.h"
#include "purr_test.h"

#include "network_players.h"

#define MACHINES 3
#define ENDS 24u
#define QUEUE 64u
#define WAIT_FRAMES 4000

static player players[MACHINES];
#define ANN (&players[0])
#define BOB (&players[1])
#define CAT (&players[2])

static int current; // The machine whose program runs: its player's frame
static double clock_now;

// A network, as the test has it answer and as it was asked, by machine.
typedef struct wire_net {
    const char *place;       // What a host's `place` writes: with no NUL in it, the buffer filled with its first letter
    int next_host;           // The machine the network names a match's next host
    int patience;            // Frames `migrated` says it isn't known yet, first
    int answer[MACHINES];    // What `migrated` tells a machine in the place of the usual: PURR_NETWORK_LOST, or 1000 for never knowing
    bool fails[MACHINES];    // What `failed` says
    bool ended;              // A host's transport heard its match end for everyone
    uint32_t new_host;       // The end the next host takes its players on, once it has one
    int told_hosts;          // Machines told they host
    int updates[MACHINES], fails_asked[MACHINES], places[MACHINES], went[MACHINES], asked[MACHINES];
    double went_at[MACHINES];
    bool fresh[MACHINES];    // `update` ran in the machine's frame
    char heard[MACHINES][PURR_NETWORK_PLACE_BYTES + 8];
    char address[MACHINES][PURR_NETWORK_ADDRESS_BYTES];
} wire_net;

static wire_net wire, spare;

typedef struct wire_end {
    wire_net *net;
    int machine;
    bool open;
    int closes;
    uint32_t head, count;
    struct {
        uint32_t from, size;
        uint8_t data[PURR_NET_MTU];
    } queue[QUEUE];
} wire_end;

static wire_end ends[ENDS];
static uint32_t ends_used;
static bool cut[MACHINES]; // Nothing the machine sends arrives, and nothing sent to it
static int late;           // Datagrams read in a frame whose `update` hadn't run

static uint32_t number_of(const wire_end *end)
{
    return (uint32_t)(end - ends) + 1u;
}

static void wire_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const wire_end *from = self;
    if (to.kind != PURR_ADDRESS_NETWORK || !to.host || to.host > ends_used || size > PURR_NET_MTU) return;
    wire_end *end = &ends[to.host - 1u];
    if (!end->open || cut[from->machine] || cut[end->machine] || end->count == QUEUE) return;
    const uint32_t at = (end->head + end->count++) % QUEUE;
    end->queue[at].from = number_of(from);
    end->queue[at].size = size;
    memcpy(end->queue[at].data, data, size);
}

static uint32_t wire_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    wire_end *end = self;
    if (!end->net->fresh[end->machine]) late++;
    while (end->count) {
        const uint32_t at = end->head;
        end->head = (end->head + 1u) % QUEUE;
        end->count--;
        if (end->queue[at].size > capacity) continue;
        memcpy(data, end->queue[at].data, end->queue[at].size);
        *from = (purr_address){PURR_ADDRESS_NETWORK, end->queue[at].from, 0};
        return end->queue[at].size;
    }
    return 0;
}

static void wire_close(void *self)
{
    wire_end *end = self;
    end->open = false;
    end->closes++;
}

static void wire_ended(void *self)
{
    wire_end *end = self;
    end->net->ended = true;
}

// An end of the machine whose frame this is, as a transport. False with none left.
static bool end_open(wire_net *net, purr_transport *out, uint32_t *number)
{
    if (ends_used == ENDS) return false;
    wire_end *end = &ends[ends_used++];
    *end = (wire_end){.net = net, .machine = current, .open = true};
    *number = number_of(end);
    *out = (purr_transport){.self = end, .send = wire_send, .receive = wire_receive, .close = wire_close, .end = wire_ended};
    return true;
}

static bool wire_host(void *self, purr_transport *out)
{
    wire_net *net = self;
    uint32_t number = 0;
    if (!end_open(net, out, &number)) return false;
    snprintf(net->address[current], sizeof net->address[current], "wire%u", (unsigned)number);
    return true;
}

// "wire" and a host's end: other text is no address. One that's nobody's is
// joined all the same, and `failed` says so.
static bool wire_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    wire_net *net = self;
    char *rest = NULL;
    if (strncmp(address, "wire", 4) != 0 || address[4] < '1' || address[4] > '9') return false;
    const unsigned long host = strtoul(address + 4, &rest, 10);
    if (*rest || host > ENDS) return false;
    uint32_t number = 0;
    if (!end_open(net, out, &number)) return false;
    *server = (purr_address){PURR_ADDRESS_NETWORK, (uint32_t)host, 0};
    snprintf(net->address[current], sizeof net->address[current], "%s", address);
    if (host > ends_used || !ends[host - 1u].open) net->fails[current] = true;
    return true;
}

static void wire_address(void *self, char *out, const size_t size)
{
    const wire_net *net = self;
    snprintf(out, size, "%s", net->address[current]);
}

static bool wire_failed(void *self)
{
    wire_net *net = self;
    net->fails_asked[current]++;
    return net->fails[current];
}

static void wire_update(void *self)
{
    wire_net *net = self;
    net->updates[current]++;
    net->fresh[current] = true;
}

static void wire_place(void *self, char *out, const size_t size)
{
    wire_net *net = self;
    net->places[current]++;
    if (strlen(net->place) >= size) memset(out, net->place[0], size); // A network that minds no NUL
    else snprintf(out, size, "%s", net->place);
}

static void wire_migrate(void *self, const char *place)
{
    wire_net *net = self;
    net->went[current]++;
    net->went_at[current] = clock_now;
    snprintf(net->heard[current], sizeof net->heard[current], "%s", place);
}

static int wire_migrated(void *self, purr_transport *out, purr_address *server)
{
    wire_net *net = self;
    const int asked = net->asked[current]++;
    if (net->ended) return PURR_NETWORK_ENDED;
    if (net->answer[current] == 1000) return PURR_NETWORK_MOVING;
    uint32_t number = 0;
    if (net->answer[current]) {
        (void)end_open(net, out, &number); // With a transport that the answer takes none of
        return net->answer[current];
    }
    if (asked < net->patience) return PURR_NETWORK_MOVING;
    if (current == net->next_host) {
        if (!end_open(net, out, &number)) return PURR_NETWORK_LOST;
        net->new_host = number;
        net->told_hosts++;
        snprintf(net->address[current], sizeof net->address[current], "wire%u", (unsigned)number);
        return PURR_NETWORK_HOSTS;
    }
    if (!net->new_host) return PURR_NETWORK_MOVING; // Its next host isn't there yet
    if (!end_open(net, out, &number)) return PURR_NETWORK_LOST;
    *server = (purr_address){PURR_ADDRESS_NETWORK, net->new_host, 0};
    snprintf(net->address[current], sizeof net->address[current], "wire%u", (unsigned)net->new_host);
    return PURR_NETWORK_JOINS;
}

// `net` as a game registers it: with host migration, or as a network that has none.
static purr_network network_of(wire_net *net, const bool migrates)
{
    purr_network network = {.self = net, .host = wire_host, .join = wire_join, .address = wire_address,
                            .failed = wire_failed, .update = wire_update};
    if (migrates) {
        network.place = wire_place;
        network.migrate = wire_migrate;
        network.migrated = wire_migrated;
    }
    return network;
}

// What the game's Purr registers before it opens or joins a match: the test's to say
static purr_network registering;

bool UseTestNetwork(void);
bool UseTestNetwork(void)
{
    purr_network_set(&registering);
    return true;
}

static void enter(player *p)
{
    current = (int)(p - players);
}

static void frame(void)
{
    clock_now += 1.0 / 60.0;
    for (int i = 0; i < MACHINES; i++) {
        player_frame(&players[i], clock_now, 1.0f / 60.0f);
        wire.fresh[i] = spare.fresh[i] = false;
    }
}

static void frames(const int count)
{
    for (int i = 0; i < count; i++) frame();
}

static void order(player *p, const Order what, const char *text)
{
    player_set_text(p, &p->local.Remote.text, text);
    p->local.Remote.order = what;
}

// Frames until `reached` says so: false if it never does.
static bool until(bool (*reached)(void))
{
    for (int i = 0; i < WAIT_FRAMES; i++) {
        if (reached()) return true;
        frame();
    }
    return false;
}

static void start(void)
{
    memset(ends, 0, sizeof ends);
    memset(cut, 0, sizeof cut);
    memset(players, 0, sizeof players);
    ends_used = 0;
    late = 0;
    clock_now = 0.0;
    wire = (wire_net){.place = "meet7", .next_host = 1};
    spare = (wire_net){.place = ""};
    registering = network_of(&wire, true);
    static const char *names[MACHINES] = {"Ann", "Bob", "Cat"};
    for (int i = 0; i < MACHINES; i++) {
        players[i].enter = enter;
        player_init(&players[i], names[i]);
    }
}

// The players' programs end. Every transport a network handed over was closed, once, and no datagram was read
// before the frame's `update`.
static void finish(void)
{
    for (int i = MACHINES - 1; i >= 0; i--) player_free(&players[i]);
    purr_network_set(NULL);
    for (uint32_t i = 0; i < ends_used; i++) PURR_CHECK(!ends[i].open && ends[i].closes == 1);
    PURR_CHECK(late == 0);
}

static bool ann_hosts(void)
{
    return player_in(ANN) && ANN->status.server && ANN->status.open && ANN->room[0];
}

static bool two_in(void)
{
    return player_in(ANN) && player_in(BOB) && ANN->local.Seen.runners == 2 && BOB->local.Seen.runners == 2;
}

static bool three_in(void)
{
    return player_in(ANN) && player_in(BOB) && player_in(CAT) && ANN->local.Seen.runners == 3 && BOB->local.Seen.runners == 3
           && CAT->local.Seen.runners == 3;
}

static bool bob_and_cat_ran(void)
{
    return BOB->local.Seen.mine > 0.5f && CAT->local.Seen.mine < -0.5f;
}

// Bob runs the match and Cat plays in it, without Ann's runner
static bool moved(void)
{
    return player_in(BOB) && BOB->status.server && player_in(CAT) && !CAT->status.server && BOB->local.Seen.runners == 2
           && CAT->local.Seen.runners == 2;
}

static bool bob_out(void)
{
    return BOB->disconnected > 0 && !player_in(BOB);
}

static bool cat_out(void)
{
    return CAT->disconnected > 0 && !player_in(CAT);
}

static bool ann_out(void)
{
    return ANN->disconnected > 0 && !player_in(ANN);
}

static uint32_t agreed_at;

static bool bob_and_cat_agree_later(void)
{
    bool same = false;
    const uint32_t tick = players_agree(BOB, CAT, &same);
    return tick > agreed_at + 30u && same;
}

static float cat_was;

static bool bob_sees_cat_run(void)
{
    return BOB->local.Seen.others > cat_was + 0.5f && CAT->local.Seen.mine > cat_was + 0.5f;
}

// Ann hosts a match on the network, and the others named join it
static bool match_of(const int joiners)
{
    order(ANN, Order_Host, "");
    if (!until(ann_hosts)) return false;
    order(BOB, Order_Join, ANN->room);
    if (joiners > 1) order(CAT, Order_Join, ANN->room);
    return until(joiners > 1 ? three_in : two_in);
}

PURR_TEST(own_network_match_moves_to_the_host_its_network_names)
{
    start();
    wire.patience = 3;
    PURR_REQUIRE(match_of(2));
    PURR_CHECK(strcmp(ANN->room, "wire1") == 0 && strcmp(BOB->room, "wire1") == 0 && strcmp(CAT->room, "wire1") == 0);
    char joined[PURR_NETWORK_ADDRESS_BYTES];
    PURR_CHECK(strcmp(player_text(BOB, BOB->local.Remote.text, joined, sizeof joined), "wire1") == 0); // What he joined by
    BOB->devices.keyboard.d.held = BOB->devices.keyboard.d.pressed = true;
    CAT->devices.keyboard.a.held = CAT->devices.keyboard.a.pressed = true;
    PURR_REQUIRE(until(bob_and_cat_ran));
    // Where its players meet is the host's to say, every frame, and nobody has gone anywhere
    PURR_CHECK(wire.places[0] > 30 && wire.places[1] == 0 && wire.places[2] == 0);
    PURR_CHECK(wire.went[0] + wire.went[1] + wire.went[2] == 0 && wire.asked[0] + wire.asked[1] + wire.asked[2] == 0);
    const float bob_before = BOB->local.Seen.mine, cat_before = CAT->local.Seen.mine;
    bool same = false;
    agreed_at = players_agree(BOB, CAT, &same);
    PURR_CHECK(agreed_at > 0 && same);

    // Ann leaves. Each player goes to the place she gave, once, and asks who hosts until it's known:
    // the network names Bob, and Cat joins him.
    order(ANN, Order_Leave, "");
    PURR_REQUIRE(until(moved));
    PURR_CHECK(wire.went[0] == 0 && wire.went[1] == 1 && wire.went[2] == 1);
    PURR_CHECK(strcmp(wire.heard[1], "meet7") == 0 && strcmp(wire.heard[2], "meet7") == 0);
    PURR_CHECK(wire.asked[0] == 0 && wire.asked[1] == wire.patience + 1 && wire.asked[2] >= wire.patience + 1);
    PURR_CHECK(wire.told_hosts == 1);
    // The match went on, as the same players': no machine's local code heard it end or begin
    PURR_CHECK(BOB->connected == 1 && BOB->disconnected == 0 && CAT->connected == 1 && CAT->disconnected == 0);
    PURR_CHECK(ANN->disconnected == 1 && ANN->reason == PURR_DISCONNECT_LEFT);
    PURR_CHECK(BOB->local.Seen.mine >= bob_before && CAT->local.Seen.mine <= cat_before);
    // It's joined by what the network says now, which is Bob's
    char now_at[PURR_NETWORK_ADDRESS_BYTES];
    snprintf(now_at, sizeof now_at, "wire%u", (unsigned)wire.new_host);
    PURR_CHECK(wire.new_host > 3u && strcmp(BOB->room, now_at) == 0 && strcmp(CAT->room, now_at) == 0);

    // ...and goes on: the same verified worlds on both, and Cat's input reaches the host it has now
    PURR_REQUIRE(until(bob_and_cat_agree_later));
    BOB->devices.keyboard.d.held = BOB->devices.keyboard.d.pressed = false;
    CAT->devices.keyboard.a.held = CAT->devices.keyboard.a.pressed = false;
    frames(30);
    cat_was = CAT->local.Seen.mine;
    CAT->devices.keyboard.d.held = CAT->devices.keyboard.d.pressed = true;
    PURR_REQUIRE(until(bob_sees_cat_run));
    PURR_CHECK(CAT->status.client.resyncs == 0 && CAT->status.client.world_resends == 0);
    // Where its players meet is Bob's to say from here
    const int asked = wire.places[1], ann_asked = wire.places[0];
    frames(10);
    PURR_CHECK(wire.places[1] == asked + 10 && wire.places[0] == ann_asked && wire.places[2] == 0);
    finish();
}

PURR_TEST(own_network_match_whose_host_ended_it_or_cannot_be_found_is_over)
{
    // Ann ends the match for everyone, and her goodbye never arrives. Her players wait for her, go to the place,
    // and the network says there the match was ended: nobody takes it over.
    start();
    PURR_REQUIRE(match_of(2));
    cut[0] = true;
    order(ANN, Order_End, "");
    frames(3);
    PURR_CHECK(wire.ended && !player_in(ANN));
    PURR_CHECK(player_in(BOB) && player_in(CAT)); // They haven't heard
    PURR_REQUIRE(until(bob_out) && until(cat_out));
    PURR_CHECK(BOB->reason == PURR_DISCONNECT_ENDED && CAT->reason == PURR_DISCONNECT_ENDED);
    PURR_CHECK(wire.went[1] == 1 && wire.went[2] == 1 && wire.asked[1] == 1 && wire.asked[2] == 1 && wire.told_hosts == 0);
    frames(5);
    PURR_CHECK(wire.asked[1] == 1 && wire.asked[2] == 1); // Asked no more
    finish();

    // A place that can't be reached ends the match on the machine told so, at once; a host that's never known ends
    // it after 30 seconds, and not before.
    start();
    wire.answer[1] = PURR_NETWORK_LOST;
    wire.answer[2] = 1000;
    PURR_REQUIRE(match_of(2));
    order(ANN, Order_Leave, "");
    PURR_REQUIRE(until(bob_out));
    PURR_CHECK(BOB->reason == PURR_DISCONNECT_TIMED_OUT && wire.went[1] == 1 && wire.asked[1] == 1);
    PURR_CHECK(wire.went[2] == 1 && CAT->disconnected == 0 && CAT->status.client.state == PURR_SESSION_CONNECTING);
    while (clock_now - wire.went_at[2] < 29.9) frame();
    PURR_CHECK(CAT->disconnected == 0 && CAT->status.client.state == PURR_SESSION_CONNECTING);
    PURR_REQUIRE(until(cat_out));
    PURR_CHECK(CAT->reason == PURR_DISCONNECT_TIMED_OUT);
    PURR_CHECK(clock_now - wire.went_at[2] > 30.0 && clock_now - wire.went_at[2] < 30.1);
    PURR_CHECK(wire.went[2] == 1 && wire.told_hosts == 0);
    finish();
}

PURR_TEST(own_network_match_with_no_place_to_meet_ends_with_its_host)
{
    // No place, and text that isn't one: letters and digits, 32 at the most
    static const char *const none[] = {"", "meet 7", "meet-7", "m\x01", "123456789012345678901234567890123"};
    for (size_t i = 0; i < sizeof none / sizeof *none; i++) {
        start();
        wire.place = none[i];
        PURR_REQUIRE(match_of(1));
        frames(30);
        PURR_CHECK(wire.places[0] > 30);
        order(ANN, Order_Leave, "");
        PURR_REQUIRE(until(bob_out));
        PURR_CHECK(BOB->reason == PURR_DISCONNECT_SERVER_LEFT);
        PURR_CHECK(wire.went[1] == 0 && wire.asked[1] == 0);
        finish();
    }

    // 32 of them is one: Bob goes there, and hosts the match
    start();
    wire.place = "12345678901234567890123456789012";
    PURR_REQUIRE(match_of(1));
    frames(30);
    order(ANN, Order_Leave, "");
    for (int i = 0; i < WAIT_FRAMES && !(player_in(BOB) && BOB->status.server); i++) frame();
    PURR_CHECK(player_in(BOB) && BOB->status.server && BOB->disconnected == 0);
    PURR_CHECK(wire.went[1] == 1 && strcmp(wire.heard[1], "12345678901234567890123456789012") == 0);
    finish();

    // A player whose own network has no way to move, in a match whose host's has: it ends with its host
    start();
    order(ANN, Order_Host, "");
    PURR_REQUIRE(until(ann_hosts));
    registering = network_of(&wire, false);
    order(BOB, Order_Join, ANN->room);
    PURR_REQUIRE(until(two_in));
    frames(30);
    order(ANN, Order_Leave, "");
    PURR_REQUIRE(until(bob_out));
    PURR_CHECK(BOB->reason == PURR_DISCONNECT_SERVER_LEFT && wire.went[1] == 0 && wire.asked[1] == 0);
    finish();
}

PURR_TEST(own_network_that_says_it_failed_ends_the_match_once)
{
    start();
    wire.place = "";
    PURR_REQUIRE(match_of(1));
    // Asked every frame of each machine whose match is on it, and of no other
    const int ann = wire.fails_asked[0], bob = wire.fails_asked[1];
    frames(20);
    PURR_CHECK(wire.fails_asked[0] == ann + 20 && wire.fails_asked[1] == bob + 20 && wire.fails_asked[2] == 0);
    PURR_CHECK(ANN->disconnected == 0 && BOB->disconnected == 0);

    // Cat joins a match that's nobody's: the text reads as an address, so the join goes ahead, and the network
    // says at the next frame that it can't go on
    const uint32_t ends_before = ends_used;
    order(CAT, Order_Join, "wire20");
    frame();
    PURR_CHECK(ends_used == ends_before + 1u && wire.fails_asked[2] == 0 && CAT->disconnected == 0);
    frame();
    PURR_CHECK(wire.fails_asked[2] == 1 && CAT->disconnected == 1 && CAT->reason == PURR_DISCONNECT_FAILED);
    PURR_CHECK(CAT->status.client.state == PURR_SESSION_OFFLINE);
    frames(20);
    PURR_CHECK(wire.fails_asked[2] == 1 && CAT->disconnected == 1); // Not asked again for that match

    // The network a match is hosted on goes: the match ends on its host with Failed, and its player hears the host left
    wire.fails[0] = true;
    const int before = wire.fails_asked[0];
    PURR_REQUIRE(until(ann_out) && until(bob_out));
    PURR_CHECK(ANN->reason == PURR_DISCONNECT_FAILED && wire.fails_asked[0] == before + 1);
    PURR_CHECK(BOB->reason == PURR_DISCONNECT_SERVER_LEFT);
    frames(20);
    PURR_CHECK(wire.fails_asked[0] == before + 1 && ANN->disconnected == 1);
    finish();
}

PURR_TEST(own_network_update_runs_every_frame_for_the_registered_network_and_a_matchs_own)
{
    start();
    const purr_network main_network = network_of(&wire, true), other = network_of(&spare, true);
    // Nothing registered: nothing runs
    frames(5);
    PURR_CHECK(wire.updates[0] + wire.updates[1] + wire.updates[2] == 0);

    // Registered: once a frame of each machine, in no match
    purr_network_set(&main_network);
    frames(10);
    PURR_CHECK(wire.updates[0] == 10 && wire.updates[1] == 10 && wire.updates[2] == 10);

    // In a match on it: still once
    PURR_REQUIRE(match_of(1));
    int was[MACHINES] = {wire.updates[0], wire.updates[1], wire.updates[2]};
    frames(10);
    PURR_CHECK(wire.updates[0] == was[0] + 10 && wire.updates[1] == was[1] + 10 && wire.updates[2] == was[2] + 10);

    // Another registered meanwhile: it runs on every machine, and the one the match is on where the match is
    purr_network_set(&other);
    for (int i = 0; i < MACHINES; i++) was[i] = wire.updates[i];
    frames(10);
    PURR_CHECK(spare.updates[0] == 10 && spare.updates[1] == 10 && spare.updates[2] == 10);
    PURR_CHECK(wire.updates[0] == was[0] + 10 && wire.updates[1] == was[1] + 10 && wire.updates[2] == was[2]);
    PURR_CHECK(player_in(ANN) && player_in(BOB) && strcmp(BOB->room, "wire1") == 0); // The match stays on its own

    // None registered: the match's own runs on
    purr_network_set(NULL);
    frames(10);
    PURR_CHECK(spare.updates[0] == 10 && spare.updates[1] == 10 && spare.updates[2] == 10);
    PURR_CHECK(wire.updates[0] == was[0] + 20 && wire.updates[1] == was[1] + 20 && wire.updates[2] == was[2]);

    // ...until the machine leaves the match
    order(BOB, Order_Leave, "");
    frames(3);
    was[0] = wire.updates[0];
    was[1] = wire.updates[1];
    frames(10);
    PURR_CHECK(!player_in(BOB) && wire.updates[1] == was[1] && wire.updates[0] == was[0] + 10);
    finish();
}
