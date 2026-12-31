// Private to session.c, which includes it. In a sharded match a machine has a client for each shard it follows
// (purr/shard_client.h), and each predicts its own shard alone. What leaves one for another goes in a message, which the
// shard it left keeps in its world until the other has it (purr_shard_game.outbox): so the client of the shard it left
// has predicted that message, and the other's client is given it, for the tick its server will have it in. It predicts
// with it from there. Without it, whatever crosses a border would stand still on the screen from then until that shard's
// server has said that it came: a round trip.
//
// It is a guess as any other. Only predicted worlds have it, each tick confirmed runs as the server says, and nothing of
// it is sent. The guess goes as soon as the shard it left predicts otherwise, or the other's confirmed world has it.
#pragma once

#define HAND_OVERS_MOST 4u // Borders one thing crosses in the ticks predicted that one update looks for: the next finds more

typedef struct arrival {
    uint32_t from, number; // Which shard sent it, and its number there
    uint32_t tick;         // This client's: the world before that tick has it
    uint32_t size;
    uint8_t *data;
    bool there; // The shard it left still says so
} arrival;

struct arrivals {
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
    return c->arrivals && c->arrivals->count && c->arrivals->items[0].tick <= tick;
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
        c->arrivals->sent = purr_alloc_zeroed(c->arrivals->sent_room, sizeof *c->arrivals->sent);
        c->arrivals->changed = UINT32_MAX;
    }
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
    for (uint32_t i = 0; i < a->count; i++) {
        arrival *is = &a->items[i];
        if (is->from != from || is->number != number) continue;
        if (is->tick == tick && is->size == size && memcmp(is->data, data, size) == 0) {
            is->there = true;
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
    a->items[at] = (arrival){from, number, tick, size, copy, true};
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

// What it was given is as it is now: true where ticks it had predicted ran again
static bool arrivals_settle(purr_client *const *clients, const uint32_t count, const uint32_t to)
{
    purr_client *c = clients[to];
    struct arrivals *a = c->arrivals;
    for (uint32_t i = 0; i < a->count;) {
        const arrival *is = &a->items[i];
        // The shard it left forgets it once this one's server has it, which its own frames say a little later
        const purr_client *from = is->from < count ? clients[is->from] : NULL;
        if (is->there || (arrivals_told(from) && is->number <= from->arrivals->taken)) {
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
