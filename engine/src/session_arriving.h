// Private to session.c, which includes it. In a sharded match a machine has a client for each shard it follows
// (purr/shard_client.h), and each predicts its own shard alone. What leaves one for another goes in a message, which the
// shard it left keeps in its world until the other has it (purr_shard_game.outbox): so the client of the shard it left
// has predicted that message, and the other's client is given it, for the tick its server will have it in. It predicts
// with it from there. Without it, whatever crosses a border would stand still on the screen from then until that shard's
// server has said that it came: a round trip.
//
// It is a guess as any other. Only predicted worlds have it, each tick confirmed runs as the server says, and nothing of
// it is sent. A handover goes as soon as the shard it left predicts otherwise, or the other's confirmed world has it.
// A followed neighbour's predictions can also say which ghosts enter or leave the border.
#pragma once

#define HAND_OVERS_MOST 4u // Borders one thing crosses in the ticks predicted that one update looks for: the next finds more

typedef struct arrival {
    uint32_t from, number; // Which shard sent it, and its number there
    uint32_t tick;         // This client's: the world before that tick has it
    uint32_t size;
    uint8_t *data;
    bool there; // The shard it left still says so
    bool sent;  // Its server has sent it here: no guess any more
} arrival;

// The last confirmed ghost gives the relative clock. Reports can cross a machine boundary or skip a tick.
// Match against confirmed history only. A missing world or a changed owner is no evidence for a new offset.
typedef struct held_ghost {
    purr_entity entity;
    uint32_t source;
} held_ghost;

typedef struct ghost_time {
    int64_t ahead;
    bool known, moving;
    const void *world;
} ghost_time;

struct arrivals {
    held_ghost *ghosts;
    ghost_time *times;
    uint32_t ghost_tick, ghost_count, ghost_room, time_room;
    bool *pulled;
    arrival *items; // By tick, then by who sent them and in what order
    uint32_t count, room;
    uint32_t changed;    // The first tick that goes otherwise than it was predicted: UINT32_MAX for none
    uint32_t *sent;      // For each tick kept, through which number the world before it has sent, a tick a slot
    uint32_t sent_room;
    uint32_t sent_from;  // The first tick that's so of
    uint32_t taken;      // Through which of the numbers it sent the others have said they have them
    bool together;       // What its views drew is corrected with the other shards' (purr_clients_hand_over)
};

static void arrivals_free(purr_client *c)
{
    if (!c->arrivals) return;
    for (uint32_t i = 0; i < c->arrivals->count; i++) free(c->arrivals->items[i].data);
    free(c->arrivals->ghosts);
    free(c->arrivals->times);
    free(c->arrivals->pulled);
    free(c->arrivals->items);
    free(c->arrivals->sent);
    free(c->arrivals);
    c->arrivals = NULL;
}

// `world`, the one before `tick`, as it was just run
static void arrivals_note(purr_client *c, const void *world, const uint32_t tick)
{
    if (c->arrivals) c->arrivals->sent[tick % c->arrivals->sent_room] = c->game->shards->sent(world);
}

// What it's given for `tick`, into the world before it: as ticks predicted start from the confirmed one, with what was
// for the ticks before, which came without
static bool arrivals_take(purr_client *c, void *world, const uint32_t tick, const bool starts)
{
    const struct arrivals *a = c->arrivals;
    bool taken = false;
    for (uint32_t i = 0; a && i < a->count && a->items[i].tick <= tick; i++) {
        if (!starts && a->items[i].tick != tick) continue;
        take_message(c->game, world, a->items[i].data, a->items[i].size);
        taken = true;
    }
    return taken;
}

// Whether the world before `tick` was predicted with any: it's never the server's then
static bool arrivals_in(const purr_client *c, const uint32_t tick)
{
    const struct arrivals *a = c->arrivals;
    return a && ((a->count && a->items[0].tick <= tick) || (tick && a->pulled[(tick - 1u) % a->sent_room]));
}

typedef struct arrivals_heard {
    uint32_t shard, number;
} arrivals_heard;

static void arrivals_hear(void *context, const uint32_t shard, const uint32_t number)
{
    arrivals_heard *of = context;
    if (shard == of->shard) of->number = number;
}

// Through which of `shard`'s messages its confirmed world has
static uint32_t arrivals_through(const purr_client *c, const uint32_t shard)
{
    arrivals_heard of = {shard, 0u};
    c->game->shards->taken(world_at(c, c->verified), arrivals_hear, &of);
    return of.number;
}

static void arrivals_drop(struct arrivals *a, const uint32_t i)
{
    free(a->items[i].data);
    memmove(a->items + i, a->items + i + 1u, (size_t)(a->count - i - 1u) * sizeof *a->items);
    a->count--;
}

// Its confirmed world is a later one, that other shards' messages can have come in: those are no guess any more
static void arrivals_came(purr_client *c)
{
    struct arrivals *a = c->arrivals;
    for (uint32_t i = 0; a && i < a->count;) {
        if (a->items[i].number <= arrivals_through(c, a->items[i].from)) arrivals_drop(a, i);
        else i++;
    }
}

// Its world is another from `tick` on. A game that doesn't predict, or whose worlds here lack what's hidden and what its
// shards say to each other, has none of this
static void arrivals_start(purr_client *c, const uint32_t tick)
{
    const purr_game *g = c->game;
    const purr_shard_game *api = g->shards;
    if (!api || !api->sent || !api->outbox || !api->taken || !g->world_tick || g->client_state || c->mirror
        || g->prediction == PURR_PREDICTION_DELAY) return;
    if (!c->arrivals) {
        c->arrivals = purr_alloc_zeroed(1, sizeof *c->arrivals);
        c->arrivals->sent_room = c->w.history;
        c->arrivals->pulled = purr_alloc_zeroed(c->arrivals->sent_room, sizeof(bool));
        c->arrivals->sent = purr_alloc_zeroed(c->arrivals->sent_room, sizeof *c->arrivals->sent);
        c->arrivals->changed = UINT32_MAX;
    }
    c->arrivals->ghost_tick = UINT32_MAX;
    memset(c->arrivals->pulled, 0, c->arrivals->sent_room * sizeof(bool));
    c->arrivals->sent_from = tick;
    arrivals_note(c, world_at(c, tick), tick);
    arrivals_came(c);
}

static void arrivals_change(struct arrivals *a, const uint32_t tick)
{
    if (tick < a->changed) a->changed = tick;
}

// Message `number` of shard `from` is for its world before `tick`. `late`: that shard's confirmed world had sent it before
// its client predicted that it would
static void arrivals_give(purr_client *c, const uint32_t from, const uint32_t number, const uint32_t tick, const uint8_t *data,
                          const uint32_t size, bool late)
{
    struct arrivals *a = c->arrivals;
    const bool sent = late;
    for (uint32_t i = 0; i < a->count; i++) {
        arrival *is = &a->items[i];
        if (is->from != from || is->number != number) continue;
        if (is->tick == tick && is->size == size && memcmp(is->data, data, size) == 0) {
            is->there = true;
            is->sent = sent;
            return;
        }
        arrivals_change(a, is->tick);
        arrivals_drop(a, i); // It left otherwise, or at another moment
        late = false;
        break;
    }
    // Where what's far, or another player's, isn't predicted, that is what is late: it's drawn as confirmed
    if (number <= arrivals_through(c, from) || (late && c->game->predict_far)) return;
    if (a->count == a->room) {
        a->room = a->room ? a->room * 2u : 8u;
        arrival *grown = realloc(a->items, a->room * sizeof *grown);
        if (!grown) purr_out_of_memory();
        a->items = grown;
    }
    uint32_t at = a->count++;
    for (; at; at--) {
        const arrival *before = &a->items[at - 1u];
        if (before->tick < tick || (before->tick == tick && (before->from < from || (before->from == from && before->number < number)))) break;
        a->items[at] = *before;
    }
    uint8_t *copy = purr_alloc(size);
    memcpy(copy, data, size);
    a->items[at] = (arrival){from, number, tick, size, copy, true, sent};
    arrivals_change(a, tick);
}

static bool arrivals_told(const purr_client *c)
{
    return c && c->arrivals && c->loaded;
}

static bool arrivals_ready(const purr_client *c)
{
    return arrivals_told(c) && !c->catching_up && !c->need_snapshot;
}

// What tick of the world comes after `tick` of this client's: a region counts its own from its start
static int64_t arrivals_world_tick(const purr_client *c, const uint32_t tick)
{
    return (int64_t)c->game->world_tick(world_at(c, c->verified)) + (int64_t)tick - (int64_t)c->verified;
}

static void ghost_here(void *user, purr_entity e, int32_t source)
{
    struct arrivals *a = user;
    if (source < 0 || (uint32_t)source >= a->time_room) return;
    if (a->ghost_count == a->ghost_room) {
        a->ghost_room = a->ghost_room ? a->ghost_room * 2u : 32u;
        a->ghosts = realloc(a->ghosts, a->ghost_room * sizeof *a->ghosts);
        if (!a->ghosts) purr_out_of_memory();
    }
    a->ghosts[a->ghost_count++] = (held_ghost){e, (uint32_t)source};
}

static const void *ghost_history(const purr_client *c, int64_t tick)
{
    if (tick < first_kept(c) || tick > c->ahead || !world_kept(c, (uint32_t)tick)) return NULL;
    const void *w = world_at(c, (uint32_t)tick);
    if (!w || (int64_t)c->game->world_tick(w) != arrivals_world_tick(c, (uint32_t)tick)) return NULL;
    return w;
}

static void ghost_times(purr_client *c)
{
    struct arrivals *a = c->arrivals;
    const purr_shard_game *api = c->game->shards;
    if (a->time_room < c->peer_count) {
        free(a->times);
        a->times = purr_alloc_zeroed(c->peer_count, sizeof *a->times);
        a->time_room = c->peer_count;
    }
    memset(a->times, 0, a->time_room * sizeof *a->times);
    a->ghost_count = 0;
    a->ghost_tick = c->verified;
    api->held(world_at(c, c->verified), ghost_here, a);
    for (uint32_t i = 0; i < a->ghost_count; i++) {
        const held_ghost g = a->ghosts[i];
        purr_client *home = g.source < c->peer_count ? c->peers[g.source] : NULL;
        ghost_time *time = &a->times[g.source];
        if (time->moving || home == c || !arrivals_ready(home) || c->game != home->game) continue;
        // A report after tick T is normally applied before T+1. Use the latest overlapping confirmed worlds.
        const int64_t base = arrivals_world_tick(c, 0) - arrivals_world_tick(home, 0);
        const int64_t last = (int64_t)home->verified - base + 1;
        const int64_t here = last < c->verified ? last : c->verified;
        const void *local = ghost_history(c, here);
        if (!local) continue;
        // A stationary first ghost says nothing about delay. Prefer a changing one.
        // Look up to the prediction horizon either side of the usual one-tick delay.
        for (int64_t k = 0; k <= 2 * (int64_t)c->w.prediction; k++) {
            const int64_t offset = base + (k & 1 ? -(k + 1) / 2 : k / 2);
            const int64_t at = here + offset - 1;
            const void *there = at <= home->verified ? ghost_history(home, at) : NULL;
            if (!there) continue;
            const int same = api->pull(NULL, local, there, g.entity, g.source);
            if (same < 0) break;
            if (same) continue;
            const void *before = ghost_history(home, at - 1);
            time->moving = before && api->pull(NULL, local, before, g.entity, g.source) > 0;
            if (!time->known || time->moving) time->ahead = offset;
            time->known = true;
            break;
        }
    }
}

// Which tick of a neighbour's goes with one of its own. Asked before the ticks beside run too (session_anew.h): it looks at
// confirmed worlds, which those have none of. False where no ghost is held
static bool ghosts_timed(purr_client *c)
{
    const struct arrivals *a = c->arrivals;
    const purr_shard_game *api = c->game->shards;
    if (!a || !api->pull || !api->held || !c->peer_count) return false;
    if (a->ghost_tick != c->verified) ghost_times(c);
    return true;
}

static void ghosts_before(purr_client *c, void *world, uint32_t tick)
{
    struct arrivals *a = c->arrivals;
    const purr_shard_game *api = c->game->shards;
    if (!ghosts_timed(c)) return;
    for (uint32_t i = 0; i < c->peer_count; i++) {
        ghost_time *time = &a->times[i];
        if (!time->known) continue;
        const purr_client *home = c->peers[i];
        const int64_t at = tick + time->ahead;
        time->world = arrivals_ready(home) && home->predicts ? ghost_history(home, at) : NULL;
        // The neighbour may already have confirmed this tick. Its snapshot has no far tags.
        if (time->world && at <= home->verified && home->game->predict_far)
            time->world = drawn_world(home, (uint32_t)at);
    }
    bool changed = false;
    if (api->pull_border) {
        for (uint32_t i = 0; i < c->peer_count; i++) {
            const void *there = a->times[i].world;
            if (there && api->pull_border(world, there, i, purr_player_from_index(c->player), &c->near_players)) changed = true;
        }
    } else for (uint32_t i = 0; i < a->ghost_count; i++) {
        const held_ghost g = a->ghosts[i];
        const void *there = a->times[g.source].world;
        if (there && api->pull(world, world, there, g.entity, g.source) > 0) changed = true;
    }
    // A changed ghost also rules out promoting a frame which brought no ghost at all.
    a->pulled[tick % a->sent_room] = changed;
}

// What left shard `from`, as its client has predicted it, to the clients of the shards it went to
static void arrivals_from(purr_client *const *clients, const uint32_t count, const uint32_t from)
{
    const purr_client *c = clients[from];
    struct arrivals *a = c->arrivals;
    const purr_shard_game *api = c->game->shards;
    const void *world = world_at(c, c->ahead);
    uint32_t size = 0;
    uint8_t *bytes = api->outbox(world, &size);
    purr_reader r = {bytes, size, 0, false};
    purr_shard_outgoing m;
    const uint32_t confirmed = api->sent(world_at(c, c->verified));
    a->taken = api->sent(world);
    for (bool first = true; bytes && purr_shard_next_outgoing(&r, &m);) {
        if (!m.number) continue;
        if (first) a->taken = m.number - 1u;
        first = false;
        if (m.route != PURR_SHARD_TO_SHARD || m.target >= count || !arrivals_ready(clients[m.target]) || m.target == from) continue;
        if (!m.size || m.data[0] != PURR_SHARD_ARRIVE) continue;
        purr_client *to = clients[m.target];
        // The first world that has sent it, and what tick that is there
        uint32_t tick = c->ahead;
        while (tick > a->sent_from && c->ahead - tick + 1u < a->sent_room && a->sent[(tick - 1u) % a->sent_room] >= m.number) tick--;
        const int64_t there = arrivals_world_tick(c, tick) - arrivals_world_tick(to, 0u);
        arrivals_give(to, from, m.number, there < 0 ? 0u : (uint32_t)there, m.data, m.size, m.number <= confirmed);
    }
    free(bytes);
}

// Whether a shard's server sent message `number` to shard `to`, by the confirmed tick that sent it. False where that one isn't
// kept any more: nobody can tell then
static bool arrivals_went(const purr_client *from, const uint32_t number, const uint32_t to)
{
    const struct arrivals *a = from->arrivals;
    uint32_t tick = from->verified;
    while (tick > a->sent_from && from->ahead - tick + 1u < a->sent_room && a->sent[(tick - 1u) % a->sent_room] >= number) tick--;
    if (tick < first_kept(from) || !world_kept(from, tick)) return false;
    uint32_t size = 0;
    uint8_t *bytes = from->game->shards->outbox(world_at(from, tick), &size);
    purr_reader r = {bytes, size, 0, false};
    purr_shard_outgoing m = {0};
    while (bytes && purr_shard_next_outgoing(&r, &m) && m.number != number) m = (purr_shard_outgoing){0};
    free(bytes);
    return m.number == number && m.route == PURR_SHARD_TO_SHARD && m.target == to;
}

// What it was given is as it is now: true where ticks it had predicted ran again
static bool arrivals_settle(purr_client *const *clients, const uint32_t count, const uint32_t to)
{
    purr_client *c = clients[to];
    struct arrivals *a = c->arrivals;
    for (uint32_t i = 0; i < a->count;) {
        arrival *is = &a->items[i];
        // The shard it left forgets it once this one's server has it, which its own frames say a little later. A message of
        // that number can have gone to another shard than was guessed, and this one never hears of it
        const purr_client *from = is->from < count ? clients[is->from] : NULL;
        if (is->there || (arrivals_told(from) && is->number <= from->arrivals->taken
                          && (is->sent || arrivals_went(from, is->number, to)))) {
            is->sent |= !is->there;
            i++;
            continue;
        }
        arrivals_change(a, is->tick);
        arrivals_drop(a, i);
    }
    const uint32_t changed = a->changed;
    a->changed = UINT32_MAX;
    if (changed > c->ahead || c->ahead == c->verified) return false;
    predict_from(c, changed > c->verified ? changed - 1u : c->verified); // The world before `changed` has it already
    return true;
}

static bool arrivals_together(const purr_client *c)
{
    return c->arrivals && c->arrivals->together;
}

// Views drew all of the worlds as one, so what an update changed of that is told of all of them
static void arrivals_correct(purr_client *const *clients, const uint32_t count)
{
    purr_view_correction all[PURR_SESSION_VIEWS + 1u];
    purr_client *of[PURR_SESSION_VIEWS + 1u];
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!clients[i] || !clients[i]->arrivals) continue;
        clients[i]->arrivals->together = true;
        if (n > PURR_SESSION_VIEWS) finish_view_correction(clients[i]);
        else if (view_correction_of(clients[i], &all[n])) of[n++] = clients[i];
    }
    for (uint32_t i = 0; i < n; i++) {
        all[i].shards = all;
        all[i].shard_count = n;
        if (of[i]->desc.correct_views) of[i]->desc.correct_views(of[i]->desc.user, &all[i]);
    }
    for (uint32_t i = 0; i < n; i++) discard_view_correction(of[i]);
    for (uint32_t i = 0; i < count; i++) {
        if (clients[i] && clients[i]->arrivals) settle_born(clients[i]);
    }
}

void purr_clients_hand_over(purr_client *const *clients, const uint32_t count)
{
    bool again = true;
    for (uint32_t n = 0; again && n < HAND_OVERS_MOST; n++) {
        for (uint32_t i = 0; i < count; i++) {
            for (uint32_t k = 0; clients[i] && clients[i]->arrivals && k < clients[i]->arrivals->count; k++) {
                clients[i]->arrivals->items[k].there = false;
            }
        }
        for (uint32_t i = 0; i < count; i++) {
            if (arrivals_told(clients[i])) arrivals_from(clients, count, i);
        }
        again = false;
        for (uint32_t i = 0; i < count; i++) {
            if (arrivals_ready(clients[i])) again |= arrivals_settle(clients, count, i);
        }
    }
    arrivals_correct(clients, count);
}

// Shards borrow one another's history only while the set the machine follows is stable.
void purr_clients_update(purr_client *const *clients, uint32_t count, double now)
{
    for (uint32_t i = 0; i < count; i++) {
        if (!clients[i]) continue;
        clients[i]->peers = clients;
        clients[i]->peer_count = count;
        if (clients[i]->arrivals) clients[i]->arrivals->ghost_tick = UINT32_MAX;
        purr_client_update(clients[i], now);
    }
    purr_clients_hand_over(clients, count);
    for (uint32_t i = 0; i < count; i++) {
        if (!clients[i]) continue;
        clients[i]->peer_count = 0;
        clients[i]->peers = NULL;
    }
}
