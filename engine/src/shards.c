#include "purr/shards.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/engine.h"
#include "purr/hosting.h"
#include "purr/shard_agent.h"
#include "purr/shard_coordinator.h"
#include "purr/storage.h"
#include "purr/time.h"

// See purr/shards.h. Every shard of the world in this process: each its server
// and its agent (purr/shard_agent.h), and the world's coordinator
// (purr/shard_coordinator.h), which they report to and take instructions
// from each update, as they would across machines.

// A shard's server's journal goes to the world's (purr_shards_desc.journal), as that shard's
typedef struct journal_ref {
    purr_shards *s;
    uint32_t shard;
} journal_ref;

// What a replayed tick asked the store to save and delete
typedef struct again {
    uint32_t since; // Its ticks since the checkpoint
    uint32_t shard;
    purr_storage asked;
} again;

typedef struct here {
    purr_server *server;
    purr_shard_agent *agent;
    uint64_t match;        // What its host knows it by
    uint32_t ticks_before; // Its ticks before its server's first: the journal numbers them on from there
    journal_ref *journal;
    double took; // Its server's updates in the world's last one, in seconds...
    float busy;  // ...over the time since the one before, measured here
} here;

struct purr_shards {
    purr_shards_desc desc;
    const purr_game *game;
    const purr_shard_game *api;
    uint32_t tick_rate;
    float dt;
    purr_shard_coordinator *coordinator;
    here *shards;
    uint32_t room;
    // Recovering: each shard's journal records since the checkpoint
    purr_shards_records records;
    void *records_user;
    bool failed;
    // ...and what their ticks asked the store to keep, to carry out again once every shard's are run
    struct again *again;
    uint32_t again_count, again_room;
    uint64_t ghost_bytes_gone; // What stopped shards' agents sent of ghosts
    double updated; // When it last updated
    // The world's clock: `due` ticks of Time.tick were due at `since`, and another every 1 / tick_rate seconds after
    double since;
    int64_t due;
    purr_owed_ticks owed;
};

static void shard_journal(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    const journal_ref *j = user;
    // Numbered on from its ticks before this server, when it went on from a checkpoint
    const uint32_t before = j->s->shards[j->shard].ticks_before;
    if (!before || size < 4u) {
        j->s->desc.journal(j->s->desc.user, j->shard, tick, record, size);
        return;
    }
    uint8_t *numbered = purr_alloc(size);
    memcpy(numbered, record, size);
    const uint32_t on = before + tick;
    for (uint32_t k = 0; k < 4u; k++) numbered[k] = (uint8_t)(on >> (8u * k));
    j->s->desc.journal(j->s->desc.user, j->shard, on, numbered, size);
    free(numbered);
}

static here *grow(purr_shards *s, const uint32_t id)
{
    if (id >= s->room) {
        const uint32_t room = id + 8u;
        here *grown = realloc(s->shards, room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        memset(grown + s->room, 0, (room - s->room) * sizeof *grown);
        s->shards = grown;
        s->room = room;
    }
    return &s->shards[id];
}

// A shard's world, from a checkpoint's and its journal's records since, run again
static bool replay(purr_shards *s, const uint32_t shard, void *world, uint32_t *next)
{
    const uint8_t *record = NULL;
    uint32_t size = 0;
    const uint32_t from = *next;
    // What each tick asks the store is gathered as it runs again: its saves and deletes are carried out again
    // (carry_again); its loads and listings were answered in the records, or are asked again by the tasks that wait
    purr_storage asked = {0};
    bool ok = true;
    if (s->game->stored) purr_engine_of(s->game)->storage_bind(world, &asked);
    for (uint32_t index = 0; ok && s->records && s->records(s->records_user, shard, index, &record, &size); index++) {
        uint32_t tick;
        ok = purr_replay_tick(record, size, &tick);
        if (!ok || tick < *next) continue; // From before the checkpoint
        ok = tick == *next && purr_replay(s->game, world, record, size, s->desc.jobs);
        if (!ok) break;
        (*next)++;
        purr_storage writes = {0};
        purr_storage_take_writes(&writes, &asked);
        if (!writes.count) {
            purr_storage_free(&writes);
            continue;
        }
        if (s->again_count == s->again_room) {
            s->again_room = s->again_room ? s->again_room * 2u : 64u;
            again *grown = realloc(s->again, s->again_room * sizeof *grown);
            if (!grown) purr_out_of_memory();
            s->again = grown;
        }
        s->again[s->again_count++] = (again){tick - from, shard, writes};
    }
    if (s->game->stored) purr_engine_of(s->game)->storage_unbind(world);
    purr_storage_free(&asked);
    return ok;
}

static int again_order(const void *a, const void *b)
{
    const again *x = a, *y = b;
    if (x->since != y->since) return x->since < y->since ? -1 : 1;
    return x->shard < y->shard ? -1 : x->shard > y->shard;
}

static void nobody(void *user, uint8_t *message, const uint32_t size)
{
    (void)user;
    (void)size;
    free(message);
}

static void forget_again(purr_shards *s)
{
    for (uint32_t i = 0; i < s->again_count; i++) purr_storage_free(&s->again[i].asked);
    free(s->again);
    s->again = NULL;
    s->again_count = s->again_room = 0;
}

// The replayed ticks' saves and deletes, carried out again and on the disk before any shard's next tick
static bool carry_again(purr_shards *s)
{
    bool ok = true;
    if (s->again_count && s->desc.io) {
        qsort(s->again, s->again_count, sizeof *s->again, again_order);
        uint64_t next = 0;
        for (uint32_t i = 0; i < s->again_count; i++) purr_storage_serve(&s->again[i].asked, s->desc.io, &next, nobody, NULL);
        purr_storage_line none = {0};
        ok = purr_storage_settle(&none, s->desc.io);
    }
    forget_again(s);
    return ok;
}

// The ticks so far are kept: what they asked of the store goes to it
static void release(purr_shards *s)
{
    if (!s->desc.journal) return;
    for (uint32_t i = 0; i < s->room; i++) {
        if (s->shards[i].server) purr_server_store_release(s->shards[i].server);
    }
}

bool purr_shards_settle(purr_shards *s)
{
    bool ok = true;
    if (s->desc.flush) s->desc.flush(s->desc.user);
    release(s);
    for (uint32_t i = 0; i < s->room; i++) {
        if (s->shards[i].server && !purr_server_store_settle(s->shards[i].server)) ok = false;
    }
    return ok;
}

static void start(purr_shards *s, const purr_shard_action *a, const double now)
{
    void *world = purr_alloc_zeroed(1, s->game->world_size);
    uint32_t next = a->tick;
    purr_storage asked = {0};
    if (a->world) {
        if (!s->game->unpack_world(world, a->world, a->world_size) || !replay(s, a->shard, world, &next)) {
            s->failed = true;
            if (s->game->free_world) s->game->free_world(world);
            free(world);
            return;
        }
    } else {
        // A shard that starts later starts at the world's tick, the root's. What the start asks of the store (its
        // EarlySpawned handlers' saves and loads) is kept beside the world, for the server to carry out with its first tick
        if (s->game->stored) purr_engine_of(s->game)->storage_bind(world, &asked);
        s->api->start(world, s->dt, a->shard == PURR_SHARD_ROOT ? s->desc.start : NULL, s->desc.seed, a->tick, a->config,
                      a->config_size);
        if (s->game->stored) purr_engine_of(s->game)->storage_unbind(world);
    }
    purr_server_desc d = {0};
    d.asked = &asked;
    d.game = s->game;
    d.tick_rate = s->tick_rate;
    d.dt = s->dt;
    d.world = world;
    d.seed = s->desc.seed;
    d.jobs = s->desc.jobs;
    d.io = s->desc.io;
    d.hold_store = s->desc.journal != NULL; // The store hears of a tick once its record is kept (release)
    d.closed = a->shard != PURR_SHARD_ROOT; // Players join the world at the root, and a region takes those it's told of
    if (s->desc.transports) s->desc.transports(s->desc.user, a->shard, d.transports);
    here *h = grow(s, a->shard);
    h->ticks_before = a->world ? next : 0u;
    if (s->desc.journal) { // Its ticks go to the world's journal, as this shard's
        if (!h->journal) {
            h->journal = purr_alloc(sizeof *h->journal);
            *h->journal = (journal_ref){s, a->shard};
        }
        d.journal_user = h->journal;
        d.journal = shard_journal;
    }
    h->server = s->desc.host_start ? s->desc.host_start(s->desc.user, a->shard, &d, &h->match) : purr_server_create(&d, now);
    if (!h->server) purr_out_of_memory();
    h->agent = purr_shard_agent_create(s->game, h->server, a->shard, h->ticks_before, a->world != NULL);
    if (!h->agent) purr_out_of_memory();
    purr_shard_coordinator_set_match(s->coordinator, a->shard, h->match);
    purr_storage_free(&asked); // What a host that made no server of ours left of it
    if (s->game->free_world) s->game->free_world(world);
    free(world);
}

static void stop(purr_shards *s, const uint32_t id)
{
    if (id >= s->room) return;
    here *h = &s->shards[id];
    if (h->server && s->desc.journal) { // What its last ticks asked of the store, their records kept first
        if (s->desc.flush) s->desc.flush(s->desc.user);
        purr_server_store_release(h->server);
    }
    if (h->server && s->desc.host_start) {
        if (s->desc.host_stop) s->desc.host_stop(s->desc.user, id, h->match);
    } else if (h->server) {
        purr_server_destroy(h->server);
    }
    s->ghost_bytes_gone += purr_shard_agent_ghost_bytes(h->agent);
    purr_shard_agent_destroy(h->agent);
    free(h->journal);
    *h = (here){0};
}

// What the coordinator decided, done
static void act(purr_shards *s, const double now)
{
    const purr_shard_action *actions;
    const uint32_t count = purr_shard_coordinator_actions(s->coordinator, &actions);
    for (uint32_t i = 0; i < count; i++) {
        const purr_shard_action *a = &actions[i];
        switch (a->kind) {
        case PURR_SHARD_ACTION_START: start(s, a, now); break;
        case PURR_SHARD_ACTION_STOP: stop(s, a->shard); break;
        case PURR_SHARD_ACTION_CHECKPOINT:
            // Everything asked of the store before it is there first: what's after it is in the journal
            if (s->desc.checkpoint && !purr_shards_settle(s)) {
                fputs("purr: couldn't save the world's data to the store, so no checkpoint can be made\n", stderr);
                abort();
            }
            if (s->desc.checkpoint) s->desc.checkpoint(s->desc.user, a->data, a->size);
            purr_shard_coordinator_kept(s->coordinator);
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// The world's clock. What crosses a border goes on with its next tick in the shard it went to, so the shards run the same
// ticks, one at a time, and what they sent each other is carried before the next: a shard a tick behind would run that
// tick again for what came, and one a tick ahead would never run it. What their machine is too slow for is dropped for
// all of them, and one that went on from fewer ticks than the others (a journal that lacks the last) runs those first.

// The tick a shard's world runs next
static int64_t tick_of(const purr_shards *s, const here *h)
{
    return (int64_t)s->game->world_tick(purr_server_world(h->server));
}

// The first and the last tick a shard that goes on runs next, false where none does
static bool ticks_of(const purr_shards *s, int64_t *first, int64_t *last)
{
    bool any = false;
    for (uint32_t i = 0; i < s->room; i++) {
        const here *h = &s->shards[i];
        if (!h->server || purr_server_ended(h->server)) continue;
        const int64_t tick = tick_of(s, h);
        if (!any || tick < *first) *first = tick;
        if (!any || tick > *last) *last = tick;
        any = true;
    }
    return any;
}

static int64_t due_by(const purr_shards *s, const double now)
{
    return s->due + (int64_t)purr_ticks_between(s->since, now, s->tick_rate);
}

// Whether a player of another machine is on any shard
static bool others(const purr_shards *s)
{
    for (uint32_t i = 0; i < s->room; i++) {
        if (s->shards[i].server && purr_server_others(s->shards[i].server)) return true;
    }
    return false;
}

// Each server's clock: no further than the world's next tick, with `more` if another update of it follows at once
static void set_clocks(purr_shards *s, const int64_t first, const bool more)
{
    const uint32_t most = PURR_TICKS_PER_UPDATE + (others(s) && !s->owed.swamped ? purr_owed_most(s->tick_rate) : 0u);
    for (uint32_t i = 0; i < s->room; i++) {
        const here *h = &s->shards[i];
        if (!h->server) continue;
        const int64_t before = tick_of(s, h) - (int64_t)purr_server_tick(h->server); // Its world's ticks before this server's
        const int64_t through = first + 1 - before;
        purr_server_set_clock(h->server, &(purr_world_clock){.since = s->since, .due = s->due - before,
            .through = through > 0 ? (uint32_t)through : 0u, .most = most, .more = more});
    }
}

// The world goes on from its furthest shard's tick, now
static void start_clock(purr_shards *s, const double now)
{
    int64_t first = 0, last = 0;
    (void)ticks_of(s, &first, &last);
    s->since = s->updated = now;
    s->due = last;
    s->owed.behind_since = -1.0;
    set_clocks(s, first, false);
}

// Each shard reports, the coordinator decides, and each shard does as it's told
static void round_of(purr_shards *s, const double now)
{
    for (uint32_t i = 0; i < s->room; i++) {
        if (!s->shards[i].agent) continue;
        uint32_t size = 0;
        purr_shard_agent_busy(s->shards[i].agent, s->desc.busy ? s->desc.busy(s->desc.user, i) : s->shards[i].busy);
        uint8_t *report = purr_shard_agent_report(s->shards[i].agent, &size);
        if (!purr_shard_coordinator_report(s->coordinator, report, size)) {
            fprintf(stderr, "purr: the coordinator refused shard %u's report\n", (unsigned)i);
            abort();
        }
        free(report);
    }
    purr_shard_coordinator_step(s->coordinator, now);
    act(s, now);
    for (uint32_t i = 0; i < s->room; i++) {
        if (!s->shards[i].agent) continue;
        uint32_t size = 0;
        uint8_t *instructions = purr_shard_coordinator_instructions(s->coordinator, i, &size);
        if (instructions && !purr_shard_agent_apply(s->shards[i].agent, instructions, size)) {
            fprintf(stderr, "purr: shard %u refused its coordinator's instructions\n", (unsigned)i);
            abort();
        }
        free(instructions);
    }
}

static bool setup(purr_shards *s, const purr_shards_desc *desc)
{
    if (!desc || !desc->game || !desc->game->shards) return false;
    s->desc = *desc;
    s->game = desc->game;
    s->api = desc->game->shards;
    s->tick_rate = desc->tick_rate ? desc->tick_rate : desc->game->tick_rate ? desc->game->tick_rate : 60u;
    s->dt = desc->dt > 0.0f ? desc->dt : 1.0f / (float)s->tick_rate;
    return true;
}

static purr_shard_coordinator_desc coordinator_desc(const purr_shards *s)
{
    purr_shard_coordinator_desc d = {
        .players = purr_game_players(s->game),
        .range = s->api->range,
        .dims = s->api->dims,
        .world = s->desc.world,
        .split = {s->desc.split[0], s->desc.split[1], s->desc.split[2]},
        .most_entities = s->desc.most_entities,
        .busiest = s->desc.busiest,
        .checkpoints = s->desc.checkpoint != NULL,
        .checkpoint_seconds = s->desc.checkpoint_seconds,
        .layout = s->game->hash,
        .world_id = {s->desc.world_id[0], s->desc.world_id[1]},
    };
    memcpy(d.simulation, purr_game_simulation(s->game), sizeof d.simulation);
    return d;
}

purr_shards *purr_shards_create(const purr_shards_desc *desc, const double now)
{
    purr_shards *s = calloc(1, sizeof *s);
    if (!s || !setup(s, desc)) {
        free(s);
        return NULL;
    }
    const purr_shard_coordinator_desc d = coordinator_desc(s);
    s->coordinator = purr_shard_coordinator_create(&d, now);
    if (!s->coordinator) {
        free(s);
        return NULL;
    }
    act(s, now); // The root and the regions start
    start_clock(s, now);
    return s;
}

void purr_shards_destroy(purr_shards *s)
{
    if (!s) return;
    for (uint32_t i = 0; i < s->room; i++) stop(s, i);
    forget_again(s);
    free(s->shards);
    purr_shard_coordinator_destroy(s->coordinator);
    free(s);
}

// Shards that went on from a checkpoint ask for what was on its way to them and send what they had sent: a round says
// what each has, the next asks, and the one after carries it. They're over before the next tick, which it is for
static void catch_up(purr_shards *s, const double now)
{
    for (uint32_t rounds = 0; rounds < 3u; rounds++) round_of(s, now);
}

static void update_servers(purr_shards *s, const double now)
{
    for (uint32_t i = 0; i < s->room; i++) {
        here *h = &s->shards[i];
        if (!h->server) continue;
        const uint64_t began = purr_time_now_ns();
        purr_server_update(h->server, now);
        h->took += (double)(purr_time_now_ns() - began) * 1e-9;
        if (s->desc.host_start && s->game->endless) (void)s->game->endless(true); // It has ended by its own (purr_hosting_update)
    }
}

// What the shards' ticks sent each other, once the ticks are kept: before that nothing goes on, and the store hears nothing
static void carry(purr_shards *s, const double now)
{
    if (s->desc.flush) s->desc.flush(s->desc.user);
    release(s);
    round_of(s, now);
    // A checkpoint begun is gathered at once: every shard is here
    for (uint32_t rounds = 0; rounds < 4u && purr_shard_coordinator_checkpointing(s->coordinator); rounds++) round_of(s, now);
}

void purr_shards_update(purr_shards *s, const double now)
{
    const double since = now - s->updated;
    s->updated = now;
    int64_t first = 0, last = 0;
    bool goes_on = ticks_of(s, &first, &last);
    // What the machine is too slow for is dropped for every shard alike
    const int64_t behind = goes_on ? due_by(s, now) - first - (int64_t)PURR_TICKS_PER_UPDATE : 0;
    const uint32_t left = behind > 0 ? behind < (int64_t)UINT32_MAX ? (uint32_t)behind : UINT32_MAX : 0u;
    const uint32_t keep = purr_owed_keep(&s->owed, left, others(s), s->tick_rate, now);
    if (left > keep) {
        s->since = now;
        s->due = first + (int64_t)PURR_TICKS_PER_UPDATE + (int64_t)keep;
        if (s->due < last) s->due = last;
    }
    for (uint32_t i = 0; i < s->room; i++) s->shards[i].took = 0.0;
    for (uint32_t ran = 1;; ran++) {
        const int64_t from = first;
        const bool hosted = s->desc.host_start && ran == 1u; // A host has updated its own
        if (!hosted) {
            set_clocks(s, first, goes_on && first + 1 < due_by(s, now) && ran < PURR_TICKS_PER_UPDATE);
            update_servers(s, now);
        }
        carry(s, now);
        goes_on = ticks_of(s, &first, &last);
        if (!goes_on || first >= due_by(s, now) || ran == PURR_TICKS_PER_UPDATE) break;
        if (first == from && !hosted) { // A shard's world is being prepared, and the whole world waits for it, as one that isn't split does
            s->since = now;
            s->due = last;
            break;
        }
    }
    set_clocks(s, first, false); // For a host's next update
    for (uint32_t i = 0; i < s->room; i++) s->shards[i].busy = since > 0.0 && since < 1.0 ? (float)(s->shards[i].took / since) : 0.0f;
}

bool purr_shards_quiet(const purr_shards *s)
{
    if (purr_shard_coordinator_checkpointing(s->coordinator)) return false;
    for (uint32_t i = 0; i < s->room; i++) {
        purr_server *server = s->shards[i].server;
        if (!server) continue;
        purr_shard_status status;
        s->api->status(purr_server_world(server), &status);
        if (status.waiting) return false; // A delivery or destroy waiting on a border, its value as this build lays it out
        uint32_t size = 0;
        for (uint32_t k = 0;; k++) {
            const uint8_t *m = purr_server_injected_message(server, k, &size);
            if (!m) break;
            if (m[0] == PURR_SHARD_ARRIVE || m[0] == PURR_SHARD_EVENT || m[0] == PURR_SHARD_SINGLETON) return false;
        }
    }
    return true;
}

void purr_shards_rebuilt(purr_shards *s, const purr_game *game, const bool laid_out_anew)
{
    s->desc.game = game;
    s->game = game;
    s->api = game->shards;
    purr_shard_coordinator_identity(s->coordinator, purr_game_simulation(game), game->hash); // Its checkpoints are this build's
    for (uint32_t i = 0; i < s->room; i++) {
        if (s->shards[i].server) (void)purr_server_drop_injected(s->shards[i].server, PURR_SHARD_GHOSTS);
        purr_shard_agent_rebuilt(s->shards[i].agent, game);
    }
    // A checkpoint of the old layout is no use to the new build
    if (laid_out_anew) purr_shard_coordinator_rebuilt(s->coordinator);
}

uint32_t purr_shards_count(const purr_shards *s)
{
    return purr_shard_coordinator_count(s->coordinator);
}

uint64_t purr_shards_ghost_bytes(const purr_shards *s)
{
    uint64_t total = 0;
    for (uint32_t i = 0; i < s->room; i++) total += purr_shard_agent_ghost_bytes(s->shards[i].agent);
    return total + s->ghost_bytes_gone;
}

purr_server *purr_shards_server(const purr_shards *s, const uint32_t shard)
{
    return shard < s->room ? s->shards[shard].server : NULL;
}

const void *purr_shards_world(const purr_shards *s, const uint32_t shard)
{
    purr_server *server = purr_shards_server(s, shard);
    return server ? purr_server_world(server) : NULL;
}

bool purr_shards_region(const purr_shards *s, const uint32_t shard, purr_shard_box *out)
{
    return purr_shard_coordinator_region(s->coordinator, shard, out);
}

void purr_shards_status(const purr_shards *s, const uint32_t shard, purr_shard_status *out)
{
    memset(out, 0, sizeof *out);
    out->id = PURR_SHARD_NONE;
    const void *world = purr_shards_world(s, shard);
    if (world) s->api->status(world, out);
}

int32_t purr_shards_owner(const purr_shards *s, const purr_entity e)
{
    return purr_shard_coordinator_owner(s->coordinator, e);
}

void purr_shards_player(purr_shards *s, const purr_player_id player, const bool joined)
{
    purr_shard_coordinator_player(s->coordinator, player, joined);
}

uint32_t purr_shards_at(const purr_shards *s, const double p[3])
{
    return purr_shard_coordinator_at(s->coordinator, p);
}

// ---------------------------------------------------------------------------
// Checkpoints (purr_shard_coordinator_save's)

static uint8_t *world_of(void *user, const uint32_t shard, uint32_t *size, uint32_t *tick)
{
    const purr_shards *s = user;
    const here *h = shard < s->room ? &s->shards[shard] : NULL;
    *size = 0;
    *tick = 0;
    if (!h || !h->server) return NULL;
    const void *world = purr_server_world(h->server);
    const uint32_t n = s->game->pack_world(world, NULL, 0);
    uint8_t *packed = purr_alloc(n ? n : 1u);
    s->game->pack_world(world, packed, n);
    *size = n;
    *tick = h->ticks_before + purr_server_tick(h->server); // The tick its journal's next record is of
    return packed;
}

uint8_t *purr_shards_save(const purr_shards *s, uint32_t *size)
{
    return purr_shard_coordinator_save(s->coordinator, world_of, (void *)(uintptr_t)s, size);
}

void purr_shards_kept(purr_shards *s)
{
    purr_shard_coordinator_saved(s->coordinator);
}

uint8_t *purr_shards_seal(purr_shards *s, uint32_t *size)
{
    *size = 0;
    if (!purr_shards_quiet(s) || !purr_shards_settle(s)) return NULL;
    uint8_t *saved = purr_shards_save(s, size);
    if (saved) (void)purr_shard_checkpoint_seal(saved, *size);
    return saved;
}

void purr_shards_identity(const purr_shards *s, uint64_t world_id[2], uint32_t *sequence)
{
    purr_shard_coordinator_world(s->coordinator, world_id, sequence);
}

static purr_shards *load(const purr_shards_desc *desc, const uint8_t *data, const uint32_t size,
                         const purr_shards_records records, void *records_user, const double now)
{
    purr_shards *s = calloc(1, sizeof *s);
    if (!s || !setup(s, desc)) {
        free(s);
        return NULL;
    }
    const purr_shard_coordinator_desc d = coordinator_desc(s);
    s->coordinator = purr_shard_coordinator_load(&d, data, size, now);
    if (!s->coordinator) {
        free(s);
        return NULL;
    }
    s->records = records;
    s->records_user = records_user;
    act(s, now); // Each shard from its world, and with records, run on through them
    s->records = NULL;
    s->records_user = NULL;
    if (s->failed || !carry_again(s)) {
        purr_shards_destroy(s);
        return NULL;
    }
    catch_up(s, now);
    start_clock(s, now);
    return s;
}

purr_shards *purr_shards_load(const purr_shards_desc *desc, const uint8_t *data, const uint32_t size, const double now)
{
    return load(desc, data, size, NULL, NULL, now);
}

purr_shards *purr_shards_recover(const purr_shards_desc *desc, const uint8_t *data, const uint32_t size,
                                 const purr_shards_records records, void *records_user, const double now)
{
    return load(desc, data, size, records, records_user, now);
}

bool purr_shards_restart(purr_shards *s, const uint32_t shard, const uint8_t *data, const uint32_t size,
                         const purr_shards_records records, void *records_user, const double now)
{
    const uint8_t *world = NULL;
    uint32_t world_size = 0, tick = 0;
    if (!s || shard >= s->room || !s->shards[shard].server
        || purr_shard_checkpoint_fits(data, size, purr_game_simulation(s->game), s->game->hash) != PURR_SHARD_CHECKPOINT_FITS
        || !purr_shard_checkpoint_world(data, size, shard, &world, &world_size, &tick)) return false;
    stop(s, shard);
    s->records = records;
    s->records_user = records_user;
    s->failed = false;
    const purr_shard_action a = {.kind = PURR_SHARD_ACTION_START, .shard = shard, .tick = tick, .world = world,
                                 .world_size = world_size};
    start(s, &a, now);
    s->records = NULL;
    s->records_user = NULL;
    // What its ticks asked the store to keep went to it as it stopped (stop): the provider is still this process's
    forget_again(s);
    if (s->failed) return false;
    purr_shard_coordinator_restarted(s->coordinator, shard);
    catch_up(s, now);
    int64_t first = 0, last = 0;
    if (ticks_of(s, &first, &last)) set_clocks(s, first, false);
    return true;
}

// ---------------------------------------------------------------------------
// A dedicated server's matches as shards

purr_server *purr_shards_hosting_start(void *hosting, const uint32_t shard, const purr_server_desc *desc, uint64_t *match)
{
    purr_hosting *host = hosting;
    *match = purr_hosting_start(host, desc);
    if (!*match) return NULL;
    (void)purr_hosting_keep(host, *match);
    if (shard == PURR_SHARD_ROOT) purr_hosting_front(host, *match);
    else (void)purr_hosting_open(host, *match); // Its server takes only players the root admitted
    return purr_hosting_server(host, *match);
}

void purr_shards_hosting_stop(void *hosting, const uint32_t shard, const uint64_t match)
{
    (void)shard;
    (void)purr_hosting_stop(hosting, match);
}
