// Private to session_consensus.h, which includes it. Other players' inputs ahead of the closed ticks they belong to
// (purr_session_add_unverified_input). They only say what this machine predicts: the closed ticks decide the match with or
// without them.
#pragma once

// How many ticks past the last closed one they may be for: as many as the relay takes them for
#define CONSENSUS_AHEAD 68u

typedef struct consensus_unverified_tick {
    uint32_t tick;
    bool held;      // Whether it is any tick's
    uint64_t came;  // Whose input is there
    uint64_t used;  // Whose this tick was predicted with, the last time it was
    uint64_t right; // Whose the closed tick has as they came
    uint8_t sizes[CONSENSUS_PLAYERS];
} consensus_unverified_tick;

struct consensus_unverified {
    consensus_unverified_tick ticks[CONSENSUS_AHEAD];
    uint32_t from;   // The first predicted tick that ran with another input than came since: UINT32_MAX for none
    uint64_t kept;   // Whose inputs weren't let go in the first tick that let any go (purr_client.let_go)
    uint8_t bytes[]; // A row of seats a tick, each as long as the longest input
};

static consensus_unverified_tick *consensus_unverified_at(const consensus_client *room, const uint32_t tick)
{
    consensus_unverified_tick *at = room->unverified ? &room->unverified->ticks[tick % CONSENSUS_AHEAD] : NULL;
    return at && at->held && at->tick == tick ? at : NULL;
}

static uint8_t *consensus_unverified_bytes(const purr_client *c, const uint32_t tick, const uint32_t player)
{
    const consensus_client *room = c->consensus;
    return room->unverified->bytes + ((size_t)(tick % CONSENSUS_AHEAD) * room->seats + player) * c->game->max_input_bytes;
}

static void consensus_forget_unverified(consensus_client *room)
{
    free(room->unverified);
    room->unverified = NULL;
}

// Whether a tick already predicted ran with another input of `player` than `c->input`
static bool consensus_ran_otherwise(const purr_client *c, const uint32_t tick, const uint32_t player)
{
    const purr_game *g = c->game;
    if (!g->world_input || !world_kept(c, tick + 1u)) return true;
    g->world_input(world_at(c, tick + 1u), player, c->scratch);
    return memcmp(c->scratch, c->input, g->input_size) != 0;
}

// One that can't be what it says changes nothing: the room goes on
static bool consensus_hear_unverified(purr_client *c, const uint32_t p, const uint32_t tick, const uint8_t *data, const uint32_t n)
{
    consensus_client *room = c->consensus;
    if (!n || !c->welcomed || !c->heard_tick || room->agreed) return false;
    if (p >= room->players || p >= room->seats || (int32_t)p == c->player || !(room->active & consensus_bit(p))) return false;
    if (tick < c->heard_tick || tick - c->heard_tick >= CONSENSUS_AHEAD || tick >= room->limit) return false;
    if (!(room->rebuilt & consensus_bit(p)) || tick < room->rebuilt_from[p]) return false; // Another build's
    if (!consensus_input(c, data, n)) return false;
    if (!room->unverified) {
        room->unverified = purr_alloc_zeroed(1, sizeof *room->unverified + (size_t)CONSENSUS_AHEAD * room->seats * c->game->max_input_bytes);
        room->unverified->from = UINT32_MAX;
    }
    consensus_unverified_tick *at = &room->unverified->ticks[tick % CONSENSUS_AHEAD];
    if (!at->held || at->tick != tick) *at = (consensus_unverified_tick){.tick = tick, .held = true};
    if (at->came & consensus_bit(p)) return false; // The first one stands: a tick may have run with it
    memcpy(consensus_unverified_bytes(c, tick, p), data, n);
    at->sizes[p] = (uint8_t)n;
    at->came |= consensus_bit(p);
    if (tick < c->ahead && tick < room->unverified->from && consensus_ran_otherwise(c, tick, p)) room->unverified->from = tick;
    return true;
}

// This machine's next input for the others to hear so (purr_session_next_input), whole. Those of closed ticks are left
// out: nobody can predict with them.
static const uint8_t *consensus_next_input(purr_client *c, uint32_t *tick, uint32_t *size)
{
    consensus_client *room = c->consensus;
    if (!c->welcomed) return NULL;
    if (room->passed < c->heard_tick) room->passed = c->heard_tick;
    while (room->passed < room->sent) {
        *tick = room->passed++;
        const uint8_t *input = own_input(c, *tick, size);
        if (input && *size) return input;
    }
    return NULL;
}

// Gives a world about to run predicted tick `tick` what came of the others' inputs of it, and says whose that is. The
// ticks after it go on from them, as from any last input.
static uint64_t consensus_use_unverified(purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    consensus_unverified_tick *at = consensus_unverified_at(c->consensus, tick);
    if (!at) return 0;
    for (uint32_t p = 0; at->came >> p; p++) {
        if (at->came & consensus_bit(p) && g->read_input(consensus_unverified_bytes(c, tick, p), at->sizes[p], c->input))
            g->set_input(world, purr_player_from_index((int32_t)p), c->input);
        if (p == CONSENSUS_PLAYERS - 1u) break;
    }
    return at->used = at->came;
}

// Whose input came for a tick so shortly before `tick` that it's still guessed to stay as it was
static uint64_t consensus_guessed(const purr_client *c, const uint32_t tick)
{
    uint64_t players = 0;
    for (uint32_t back = 0; back <= c->guess && back <= tick && back < CONSENSUS_AHEAD; back++) {
        const consensus_unverified_tick *at = consensus_unverified_at(c->consensus, tick - back);
        if (at) players |= at->came;
    }
    return players;
}

static bool consensus_has_unverified(const purr_client *c)
{
    return c->consensus && c->consensus->unverified;
}

static void consensus_let_go(purr_client *c, const uint64_t kept)
{
    if (consensus_has_unverified(c)) c->consensus->unverified->kept = kept;
}

// The first predicted tick to run again for what came: one that ran with another input, or that let one go which has
// news now. UINT32_MAX for none.
static uint32_t consensus_predict_from(purr_client *c)
{
    if (!consensus_has_unverified(c)) return UINT32_MAX;
    struct consensus_unverified *unverified = c->consensus->unverified;
    uint32_t from = unverified->from;
    if (from < c->verified) from = c->verified;
    if (c->let_go < from && (consensus_guessed(c, c->let_go) & ~unverified->kept)) from = c->let_go;
    if (from < c->ahead) return from;
    unverified->from = UINT32_MAX;
    return UINT32_MAX;
}

// The predicted ticks from `from` on run again, with all that came
static void consensus_predicted(purr_client *c, const uint32_t from)
{
    if (consensus_has_unverified(c) && from <= c->consensus->unverified->from) c->consensus->unverified->from = UINT32_MAX;
}

// `player` came or went with `tick`: what was said for them from there on isn't of who has the seat now
static void consensus_drop_unverified(consensus_client *room, const uint32_t player, const uint32_t tick)
{
    if (!room->unverified) return;
    for (uint32_t i = 0; i < CONSENSUS_AHEAD; i++) {
        consensus_unverified_tick *at = &room->unverified->ticks[i];
        if (!at->held || at->tick < tick) continue;
        at->came &= ~consensus_bit(player);
    }
}

// A tick closed: whose input it has as it came, which is what the tick is run with (`held`) even where the relay held
// an earlier one that says the same
static void consensus_close_unverified(const purr_client *c, const uint32_t tick)
{
    const consensus_client *room = c->consensus;
    consensus_unverified_tick *at = consensus_unverified_at(room, tick);
    if (!at) return;
    for (uint32_t p = 0; p < room->seats; p++) {
        if ((at->came & consensus_bit(p)) && at->sizes[p] == room->sizes[p]
            && !memcmp(consensus_unverified_bytes(c, tick, p), room->held[p], room->sizes[p])) at->right |= consensus_bit(p);
    }
}

// Whether the others' inputs of a closed tick, of whom those in `changed` have another than the tick before, are what it
// was predicted with. Byte by byte: no hash of the room's would catch a prediction kept by mistake.
static bool consensus_as_unverified(const purr_client *c, const uint32_t tick, const purr_player_set *changed)
{
    const consensus_client *room = c->consensus;
    const uint64_t others = changed->words ? changed->bits[0] & ~consensus_bit((uint32_t)c->player) : 0;
    if (!room->unverified) return !others;
    const consensus_unverified_tick *at = &room->unverified->ticks[tick % CONSENSUS_AHEAD];
    if (at->held && at->tick > tick) return false; // What it ran with is gone
    const uint64_t used = at->held && at->tick == tick ? at->used : 0;
    return !(others & ~used) && !(used & ~at->right);
}
