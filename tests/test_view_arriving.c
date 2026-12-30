#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/storage.h"
#include "purr_test.h"

// A view arriving, in a plain-data match with the hooks generated code gives
// a game that has visibility: a player sent a projection (the world without
// its `secret`), repairs by what changed (client_changes), the game saying
// when something came into the player's sight (client_came), and the server's
// store. The server's world shows the player one chunk a tick from a tick on,
// which the player's own run of those ticks can't: it has no `secret`.
enum { ARRIVING_CHUNKS = 24, ARRIVING_WORDS = 256, ARRIVING_TOOK = 16, ARRIVING_ASKS_AT = 20 };
#define ARRIVING_PLAN 0xA771B1A6u
#define ARRIVING_ALIKE 0xA771B1A7u // A plan that says the player's own run came out as the server's: nothing is sent

typedef struct arriving_world {
    uint32_t tick;
    uint32_t secret;                // The server's alone
    uint32_t shown;                 // Chunks the player has been shown
    uint32_t came;                  // Whether this tick showed one
    uint32_t answers;               // The store's answers given for the coming tick...
    uint32_t took[ARRIVING_TOOK];   // ...and how many each tick that was given any took, in order
    uint32_t took_count;
    uint32_t answered;              // All of them so far
    uint32_t in_order;              // ...and those that came in the order they were asked
    uint32_t missing;               // ...and those that found nothing
    int32_t input[2];
    uint32_t chunk[ARRIVING_CHUNKS][ARRIVING_WORDS];
} arriving_world;

// What a test asks of the match it starts
static uint32_t arriving_shows_from; // The tick the chunks start at, or 0 for never
static uint32_t arriving_loads;      // How many loads the tick ARRIVING_ASKS_AT asks of the store
static uint32_t arriving_datagram;   // The most the player's network carries in a datagram, or 0 for what any does

// What the player's machine was handed
typedef struct arriving_probe {
    uint32_t applied;      // Repairs by what changed
    uint32_t first_ticks;  // The first one that brought a chunk: how many ticks it went on by...
    uint32_t first_chunks; // ...and how many chunks it brought
    uint32_t refused;      // Bytes that weren't a repair's
    uint32_t alike;        // Repairs that said its own run was right
    uint32_t groups;       // The most groups it said its own run in
} arriving_probe;

static arriving_probe arriving;

static void arriving_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    memset(world, 0, sizeof(arriving_world));
    ((arriving_world *)world)->secret = 1;
}

static void arriving_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    arriving_world *w = world;
    w->tick++;
    if (w->answers && w->took_count < ARRIVING_TOOK) w->took[w->took_count++] = w->answers;
    w->answers = 0;
    // Only a server's world is bound to a store: a player's run of the tick asks nothing.
    if (w->tick == ARRIVING_ASKS_AT) {
        for (uint32_t i = 0; i < arriving_loads; i++) {
            char key[16];
            const int length = snprintf(key, sizeof key, "k%03u", i);
            purr_storage_ask(world, PURR_STORAGE_LOAD, (purr_str){key, length, length}, (purr_list){0}, PURR_STR_EMPTY,
                             PURR_STORAGE_TO_EVENT, (purr_entity){0});
        }
    }
    w->came = 0;
    if (w->secret && arriving_shows_from && w->tick >= arriving_shows_from && w->shown < ARRIVING_CHUNKS) {
        uint32_t word = w->tick * 0x712795A3u + 1u;
        for (uint32_t i = 0; i < ARRIVING_WORDS; i++) {
            word ^= word << 13;
            word ^= word >> 17;
            word ^= word << 5;
            w->chunk[w->shown][i] = word;
        }
        w->shown++;
        w->came = 1;
    }
}

static bool arriving_stored(void *world, const uint8_t *data, uint32_t size)
{
    arriving_world *w = world;
    purr_stored answer;
    if (!purr_stored_read(data, size, &answer) || answer.kind != PURR_STORAGE_LOAD) return false;
    char expected[16];
    const int length = snprintf(expected, sizeof expected, "k%03u", w->answered);
    if (answer.key_size == (uint32_t)length && memcmp(answer.key, expected, (size_t)length) == 0) w->in_order++;
    if (answer.outcome == PURR_STORED_MISSING) w->missing++;
    w->answered++;
    w->answers++;
    return true;
}

static void arriving_copy(void *to, const void *from) { memcpy(to, from, sizeof(arriving_world)); }
static uint64_t arriving_hash(const void *world) { return purr_hash(world, sizeof(arriving_world)); }
static void arriving_player(void *world, purr_player_id player) { (void)world; (void)player; }

// The player's projection: the world without its secret.
static uint8_t *arriving_state(const void *world, purr_player_id player, uint32_t *size)
{
    (void)player;
    arriving_world *out = malloc(sizeof *out);
    if (!out) return NULL;
    *out = *(const arriving_world *)world;
    out->secret = 0;
    *size = sizeof *out;
    return (uint8_t *)out;
}

static bool arriving_load(void *world, const uint8_t *bytes, uint32_t size)
{
    uint32_t secret;
    if (size != sizeof(arriving_world)) return false;
    memcpy(&secret, bytes + offsetof(arriving_world, secret), sizeof secret);
    if (secret) return false;
    memcpy(world, bytes, size);
    return true;
}

static uint64_t arriving_client_hash(const void *world, purr_player_id player)
{
    uint32_t size = 0;
    uint8_t *bytes = arriving_state(world, player, &size);
    const uint64_t hash = bytes ? purr_hash(bytes, size) : 0;
    free(bytes);
    return hash;
}

static void arriving_project(purr_writer *w, const void *world)
{
    const uint32_t none = 0;
    const uint32_t at = w->size;
    purr_write_bytes(w, world, sizeof(arriving_world));
    if (!w->overflow) memcpy(w->data + at + offsetof(arriving_world, secret), &none, sizeof none);
}

// What changed for the player between two worlds: here its whole projection
// of each, which the session sends as what differs between them.
static bool arriving_changes(const void *world, const void *base, const void *lineage, purr_player_id recipient,
                             uint64_t rows, const purr_client_sums *own, uint8_t *apart, purr_writer *plan,
                             purr_writer *now, purr_writer *was, uint32_t *changed_size, purr_writer *ends)
{
    (void)lineage;
    (void)rows;
    (void)recipient;
    (void)ends;
    if (own) { // One group, whose sum is always what the server's is (arriving_sums): never found otherwise
        apart[0] = own->count != 1u || own->of[0] != 7u;
        *changed_size = 0;
        purr_write_u32(plan, ARRIVING_ALIKE);
        return !plan->overflow;
    }
    purr_write_u32(plan, ARRIVING_PLAN);
    arriving_project(now, world);
    arriving_project(was, base);
    *changed_size = 0;
    return !plan->overflow && !now->overflow && !was->overflow;
}

static uint8_t *arriving_changes_base(const void *world, purr_player_id recipient, const uint8_t *plan, uint32_t plan_size,
                                      uint32_t *size, purr_writer *ends)
{
    (void)ends;
    uint32_t named = 0;
    if (plan_size == sizeof named) memcpy(&named, plan, sizeof named);
    if (named == ARRIVING_ALIKE) {
        *size = 0;
        return calloc(1, 1);
    }
    if (named != ARRIVING_PLAN) {
        arriving.refused++;
        return NULL;
    }
    return arriving_state(world, recipient, size);
}

static bool arriving_apply(void *world, const uint8_t *plan, uint32_t plan_size, const uint8_t *now, uint32_t now_size,
                           const uint8_t *was, uint32_t was_size)
{
    (void)was;
    uint32_t named = 0;
    if (plan_size == sizeof named) memcpy(&named, plan, sizeof named);
    if (named == ARRIVING_ALIKE) {
        arriving.alike++;
        return true;
    }
    if (plan_size != sizeof(uint32_t) || now_size != sizeof(arriving_world) || was_size != sizeof(arriving_world)) {
        arriving.refused++;
        return false;
    }
    const arriving_world *before = world;
    uint32_t tick, shown;
    memcpy(&tick, now + offsetof(arriving_world, tick), sizeof tick);
    memcpy(&shown, now + offsetof(arriving_world, shown), sizeof shown);
    arriving.applied++;
    if (!arriving.first_chunks && shown > before->shown) {
        arriving.first_ticks = tick - before->tick;
        arriving.first_chunks = shown - before->shown;
    }
    return arriving_load(world, now, now_size);
}

// What a player's own run of the ticks came to, in a game whose sums are the same whatever they're of
static bool arriving_sums(const void *world, const void *base, purr_player_id recipient, purr_client_sums *sums)
{
    (void)world;
    (void)base;
    (void)recipient;
    *sums = (purr_client_sums){.count = 1u, .of = {7u}};
    return true;
}

static bool arriving_back(void *world, const void *base, purr_player_id recipient, const uint8_t *apart, uint32_t groups)
{
    (void)world;
    (void)base;
    (void)recipient;
    return groups == 1u && !apart[0];
}

// The same, in as many groups as it's told there is room for, none of which came out as the server's
static bool arriving_sums_full(const void *world, const void *base, purr_player_id recipient, purr_client_sums *sums)
{
    (void)world;
    (void)base;
    (void)recipient;
    uint32_t count = 1u;
    while (count < PURR_CLIENT_GROUPS_MOST && count * 2u <= sums->count) count *= 2u;
    sums->count = count;
    for (uint32_t i = 0; i < count; i++) sums->of[i] = 7u;
    return true;
}

static bool arriving_changes_full(const void *world, const void *base, const void *lineage, purr_player_id recipient,
                                  uint64_t rows, const purr_client_sums *own, uint8_t *apart, purr_writer *plan,
                                  purr_writer *now, purr_writer *was, uint32_t *changed_size, purr_writer *ends)
{
    if (own && own->count > arriving.groups) arriving.groups = own->count;
    for (uint32_t i = 0; own && i < own->count; i++) apart[i / 8u] |= (uint8_t)(1u << i % 8u);
    return arriving_changes(world, base, lineage, recipient, rows, NULL, NULL, plan, now, was, changed_size, ends);
}

static bool arriving_back_full(void *world, const void *base, purr_player_id recipient, const uint8_t *apart, uint32_t groups)
{
    (void)recipient;
    (void)apart;
    memcpy(world, base, sizeof(arriving_world));
    return groups != 0u;
}

// A chunk came into the player's sight in the tick just checked.
static void arriving_came(const void *world, const purr_player_id *recipients, uint32_t count, bool *out)
{
    (void)recipients;
    for (uint32_t i = 0; i < count; i++) out[i] = ((const arriving_world *)world)->came != 0;
}

static void arriving_set(void *world, purr_player_id player, const void *input)
{
    ((arriving_world *)world)->input[purr_player_index(player)] = *(const int32_t *)input;
}

static void arriving_set_server(void *world, const void *input) { ((arriving_world *)world)->input[1] = *(const int32_t *)input; }
static void arriving_get(const void *world, uint32_t slot, void *input) { *(int32_t *)input = ((const arriving_world *)world)->input[slot]; }

static uint32_t arriving_write(const void *input, uint8_t *bytes, uint32_t capacity)
{
    purr_writer w = {bytes, capacity, 0, false, false};
    purr_write_u32(&w, (uint32_t)*(const int32_t *)input);
    return w.overflow ? 0 : w.size;
}

static bool arriving_read(const uint8_t *bytes, uint32_t size, void *input)
{
    if (size != 4) return false;
    purr_reader r = {bytes, size, 0, false};
    *(int32_t *)input = (int32_t)purr_read_u32(&r);
    return !r.failed;
}

static const purr_game arriving_game = {
    .hash = 0xA771B1A6u, .world_size = sizeof(arriving_world), .max_players = 1,
    .input_size = sizeof(int32_t), .max_input_bytes = 4,
    .start = arriving_start, .tick = arriving_tick, .copy_world = arriving_copy, .hash_world = arriving_hash,
    .player_joined = arriving_player, .player_left = arriving_player,
    .set_input = arriving_set, .set_server_input = arriving_set_server, .world_input = arriving_get,
    .write_input = arriving_write, .read_input = arriving_read,
    .client_state = arriving_state, .load_client_state = arriving_load, .client_hash = arriving_client_hash,
    .client_changes = arriving_changes, .client_changes_base = arriving_changes_base,
    .apply_client_changes = arriving_apply, .client_came = arriving_came,
    .stored = arriving_stored,
};

static uint8_t *arriving_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                              bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    *size = sizeof(arriving_world);
    uint8_t *bytes = malloc(*size);
    if (bytes) memcpy(bytes, world, *size);
    return bytes;
}

static bool arriving_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(arriving_world)) return false;
    memcpy(world, bytes, size);
    return true;
}

// The same match where every machine has the whole world: no projection, so a
// tick's frame carries what the store answered.
static purr_game arriving_whole_game(void)
{
    purr_game game = arriving_game;
    game.client_state = NULL;
    game.load_client_state = NULL;
    game.client_hash = NULL;
    game.client_changes = NULL;
    game.client_changes_base = NULL;
    game.apply_client_changes = NULL;
    game.client_came = NULL;
    game.pack_delta = arriving_pack;
    game.unpack_delta = arriving_unpack;
    return game;
}

// One player over 30 ms each way, 120 updates a second, for `ticks` of the
// server at 60 a second. The server's world and the player's verified one are
// copied out as they end.
typedef struct arriving_end {
    arriving_world server, player;
    purr_client_status status;
    bool ran, verified;
} arriving_end;

static arriving_end *arriving_run(const purr_game *game, const uint32_t seed, const uint32_t ticks)
{
    arriving_end *end = calloc(1, sizeof *end);
    if (!end) return NULL;
    memset(&arriving, 0, sizeof arriving);
    purr_loopback *net = purr_loopback_create(seed);
    if (net) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    purr_server *server = net ? purr_server_create(&(purr_server_desc){.game = game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0) : NULL;
    purr_transport network = net ? purr_loopback_endpoint(net, 2) : (purr_transport){0};
    if (arriving_datagram) network.datagram = arriving_datagram;
    purr_client *client = server ? purr_client_create(&(purr_client_desc){.game = game,
        .transport = network, .server = purr_loopback_address(1), .lead = 2}, 0) : NULL;
    if (client) {
        for (uint32_t step = 1; step <= ticks * 2u; step++) {
            const double now = step / 120.0;
            purr_loopback_set_time(net, now);
            purr_client_update(client, now);
            purr_server_update(server, now);
        }
        end->ran = true;
        end->server = *(const arriving_world *)purr_server_world(server);
        end->status = purr_client_status_of(client);
        const arriving_world *verified = purr_client_verified_world(client);
        if (verified) {
            end->verified = true;
            end->player = *verified;
        }
    }
    if (client) purr_client_destroy(client);
    if (server) purr_server_destroy(server);
    if (net) purr_loopback_destroy(net);
    return end;
}

// A repair asked for of one tick, where the game says entities came into the
// player's sight since, is the world as it is now: the ticks the request took
// to reach the server come with it, and every chunk shown in them.
PURR_TEST(view_arriving_is_repaired_as_the_world_is_now)
{
    arriving_shows_from = 100;
    arriving_loads = 0;
    arriving_end *end = arriving_run(&arriving_game, 4101, 240);
    PURR_REQUIRE(end && end->ran && end->verified);
    printf("    first repair of the view: %u ticks, %u chunks; %u by what changed, %u repairs\n",
           arriving.first_ticks, arriving.first_chunks, arriving.applied, end->status.repairs);
    PURR_CHECK(arriving.refused == 0 && arriving.applied > 0);
    PURR_CHECK(arriving.first_ticks >= 3 && arriving.first_chunks == arriving.first_ticks);
    // The whole view is the player's, with no world sent again.
    PURR_CHECK(end->server.shown == ARRIVING_CHUNKS && end->player.shown == ARRIVING_CHUNKS);
    PURR_CHECK(memcmp(end->player.chunk, end->server.chunk, sizeof end->server.chunk) == 0);
    PURR_CHECK(end->player.secret == 0 && end->server.secret == 1);
    PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
    PURR_CHECK(end->server.tick - end->status.verified_tick <= 8u);
    free(end);
}

// Where the game doesn't say anything came, a repair is the tick asked for,
// and the next the ticks after: the same view, a round trip later.
PURR_TEST(view_arriving_unsaid_is_repaired_a_tick_first)
{
    arriving_shows_from = 100;
    arriving_loads = 0;
    purr_game silent = arriving_game;
    silent.client_came = NULL;
    arriving_end *end = arriving_run(&silent, 4101, 240);
    PURR_REQUIRE(end && end->ran && end->verified);
    PURR_CHECK(arriving.refused == 0 && arriving.applied > 0);
    PURR_CHECK(arriving.first_ticks == 1 && arriving.first_chunks == 1);
    PURR_CHECK(end->player.shown == ARRIVING_CHUNKS);
    PURR_CHECK(memcmp(end->player.chunk, end->server.chunk, sizeof end->server.chunk) == 0);
    PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
    free(end);
}

// A repair made against what the player's machine worked out itself can come out wrong: two sums the same of what
// isn't, which here is always. It's found out by the world's hash and asked for again whole, a round trip later, with
// no world sent and nothing that isn't the server's ever confirmed. (The view goes on arriving for ticks after it, and
// those repairs the server sends one after another with nothing asked: none of them is against the player's run)
PURR_TEST(view_arriving_repaired_against_a_run_that_was_not_right_is_asked_for_whole)
{
    arriving_shows_from = 100;
    arriving_loads = 0;
    purr_game sure = arriving_game;
    sure.client_changes_sums = arriving_sums;
    sure.client_changes_back = arriving_back;
    arriving_end *end = arriving_run(&sure, 4101, 240);
    PURR_REQUIRE(end && end->ran && end->verified);
    printf("    %u said to be right, %u whole, %u repairs\n", arriving.alike, arriving.applied, end->status.repairs);
    PURR_CHECK(arriving.refused == 0 && arriving.alike > 0 && arriving.applied >= arriving.alike);
    PURR_CHECK(end->status.repairs == arriving.applied); // None of the ones that said its run was right was taken
    PURR_CHECK(end->server.shown == ARRIVING_CHUNKS && end->player.shown == ARRIVING_CHUNKS);
    PURR_CHECK(memcmp(end->player.chunk, end->server.chunk, sizeof end->server.chunk) == 0);
    PURR_CHECK(end->player.secret == 0 && end->server.secret == 1);
    PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
    free(end);
}

// What a player's machine says of its own run takes all the room its datagram has left and no more: with a byte too many
// it's never said, and the repair it's for never comes. The room is what the most groups there are need, a few bytes
// less and a few more
PURR_TEST(view_arriving_a_run_that_fills_its_datagram_is_said)
{
    arriving_shows_from = 100;
    arriving_loads = 0;
    purr_game full = arriving_game;
    full.max_input_bytes = 38;
    full.client_changes = arriving_changes_full;
    full.client_changes_sums = arriving_sums_full;
    full.client_changes_back = arriving_back_full;
    const uint32_t before = PURR_CLIENT_BEFORE_INPUTS + 3u * (full.max_input_bytes + 2u); // (session.c's `kept`)
    for (uint32_t room = 511u; room <= 516u; room++) {
        arriving_datagram = before + room;
        PURR_CHECK(arriving_datagram >= PURR_NET_MTU_LEAST);
        arriving_end *end = arriving_run(&full, 4101, 240);
        arriving_datagram = 0;
        PURR_REQUIRE(end && end->ran && end->verified);
        printf("    %u bytes of room: said in %u groups, %u repairs, at tick %u of %u\n", room, arriving.groups,
               end->status.repairs, end->status.verified_tick, end->server.tick);
        PURR_CHECK(arriving.refused == 0 && arriving.groups >= PURR_CLIENT_GROUPS_MOST / 2u);
        PURR_CHECK(end->server.shown == ARRIVING_CHUNKS && end->player.shown == ARRIVING_CHUNKS);
        PURR_CHECK(end->server.tick - end->status.verified_tick <= 8u);
        PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
        free(end);
    }
}

// A tick takes 256 of the store's answers in a game whose players are sent
// projections (PURR_STORED_PER_TICK), in the order they were asked, and the
// rest wait for the ticks after.
PURR_TEST(view_arriving_takes_256_of_the_stores_answers_a_tick)
{
    arriving_shows_from = 0;
    arriving_loads = 600;
    arriving_end *end = arriving_run(&arriving_game, 4102, 90);
    PURR_REQUIRE(end && end->ran && end->verified);
    const arriving_world *w = &end->server;
    PURR_CHECK(w->took_count == 3 && w->took[0] == PURR_STORED_PER_TICK && w->took[1] == PURR_STORED_PER_TICK && w->took[2] == 88);
    PURR_CHECK(w->answered == 600 && w->in_order == 600 && w->missing == 600);
    // The player's machine asked nothing and was given no answer: what the
    // answers changed reached it as state.
    PURR_CHECK(end->player.answered == 600 && end->player.took_count == 3 && end->player.took[2] == 88);
    PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
    PURR_CHECK(end->server.tick - end->status.verified_tick <= 8u);
    free(end);
}

// Without projections an answer is in the tick's frame, as a shard's message
// is, and a tick takes 64 (PURR_SHARD_MESSAGES_PER_TICK): every machine's run
// of the tick takes the same ones.
PURR_TEST(view_arriving_whole_worlds_take_64_of_the_stores_answers_a_tick)
{
    arriving_shows_from = 0;
    arriving_loads = 600;
    const purr_game whole = arriving_whole_game();
    arriving_end *end = arriving_run(&whole, 4103, 90);
    PURR_REQUIRE(end && end->ran && end->verified);
    const arriving_world *w = &end->server;
    PURR_CHECK(w->took_count == 10 && w->took[9] == 600u - 9u * PURR_SHARD_MESSAGES_PER_TICK);
    for (uint32_t i = 0; i < 9; i++) PURR_CHECK(w->took[i] == PURR_SHARD_MESSAGES_PER_TICK);
    PURR_CHECK(w->answered == 600 && w->in_order == 600 && w->missing == 600);
    PURR_CHECK(end->player.answered == 600 && end->player.in_order == 600 && end->player.took_count == 10);
    PURR_CHECK(end->status.state == PURR_SESSION_CONNECTED && end->status.resyncs == 0 && end->status.world_resends == 0);
    PURR_CHECK(arriving.applied == 0);
    free(end);
}
