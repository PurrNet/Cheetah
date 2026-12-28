// Private to session_consensus.h, which includes it. Other players' inputs ahead of the closed ticks they belong to
// (purr_session_add_unverified_input). They only say what this machine predicts: the closed ticks decide the match with or
// without them.
#pragma once

// How far a player's inputs may contradict the closed ticks before no more are taken: one that does counts for eight, one
// that doesn't takes one off
enum { CONSENSUS_WRONG = 8, CONSENSUS_WRONG_MOST = 64, CONSENSUS_WRONG_TICKS = 300 };

typedef struct consensus_unverified_tick {
    uint32_t tick;
    bool held;      // Whether it is any tick's
    uint64_t came;  // Whose input is there
    uint64_t used;  // Whose this tick was predicted with, the last time it was
    uint64_t same;  // ...of whom the tick would have had that very input with none given
    uint64_t right; // Whose the closed tick has as they came
    uint8_t sizes[CONSENSUS_PLAYERS];
} consensus_unverified_tick;

struct consensus_unverified {
    consensus_unverified_tick ticks[CONSENSUS_AHEAD];
    uint32_t from;   // The first predicted tick that ran with another input than came since: UINT32_MAX for none
    double ran_at;   // When ticks last ran again for what came
    uint8_t wrong[CONSENSUS_PLAYERS];          // How far a player's inputs contradict the closed ticks (CONSENSUS_WRONG)...
    uint32_t ignored_until[CONSENSUS_PLAYERS]; // ...and the closed tick from which they're taken again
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

// What the guesses did to the others' inputs in a predicted tick: whether `predict_inputs` changed any, and whose were let go
static void consensus_guess_ran(consensus_client *room, const uint32_t tick, const bool changed, const uint64_t let_go)
{
    room->guesses[tick % CONSENSUS_AHEAD] = (consensus_guess){.tick = tick, .changed = changed, .let_go = let_go};
}

// Whether predicted tick `at` isn't what it would be had `player`'s input of `tick`, which is in `c->input`, been there
static bool consensus_ran_otherwise(const purr_client *c, const uint32_t at, const uint32_t tick, const uint32_t player)
{
    const purr_game *g = c->game;
    const consensus_guess *guess = &c->consensus->guesses[at % CONSENSUS_AHEAD];
    if (guess->tick != at || (guess->let_go & consensus_bit(player))) return true;
    if (at != tick) return false;
    // The bytes alone don't say it: a guess that let a button go left no release for the tick to see
    if (guess->changed || !g->world_input || !world_kept(c, tick + 1u)) return true;
    g->world_input(world_at(c, tick + 1u), player, c->scratch);
    return memcmp(c->scratch, c->input, g->input_size) != 0;
}

// Whether the worlds this machine shows are past every seat that changed hands in the ticks it heard. Until then a program
// that asks its world who has a seat is told of who had it, so nothing is taken for a player or given out to pass on.
static bool consensus_seats_shown(const purr_client *c)
{
    return c->verified >= c->consensus->seats_from;
}

// One that can't be what it says changes nothing: the room goes on
static bool consensus_hear_unverified(purr_client *c, const uint32_t p, const uint32_t tick, const uint8_t *data, const uint32_t n)
{
    consensus_client *room = c->consensus;
    if (!n || !c->welcomed || !c->heard_tick || room->agreed || room->finished || !consensus_seats_shown(c)) return false;
    if (p >= room->players || p >= room->seats || (int32_t)p == c->player || !(room->active & consensus_bit(p))) return false;
    // Counted from the verified tick, so that none takes the place of a closed tick's that hasn't run yet
    if (tick < c->heard_tick || tick - c->verified >= CONSENSUS_AHEAD || tick >= room->limit) return false;
    if (!(room->rebuilt & consensus_bit(p)) || tick < room->rebuilt_from[p]) return false; // Another build's
    if (room->unverified && c->heard_tick < room->unverified->ignored_until[p]) return false;
    consensus_unverified_tick *at = consensus_unverified_at(room, tick);
    if (at && at->came & consensus_bit(p)) return false; // The first one stands: a tick may have run with it
    if (!consensus_input(c, data, n)) return false;
    if (!room->unverified) {
        room->unverified = purr_alloc_zeroed(1, sizeof *room->unverified + (size_t)CONSENSUS_AHEAD * room->seats * c->game->max_input_bytes);
        room->unverified->from = UINT32_MAX;
    }
    if (!at) {
        at = &room->unverified->ticks[tick % CONSENSUS_AHEAD];
        *at = (consensus_unverified_tick){.tick = tick, .held = true};
    }
    memcpy(consensus_unverified_bytes(c, tick, p), data, n);
    at->sizes[p] = (uint8_t)n;
    at->came |= consensus_bit(p);
    // It's what the ticks after it are guessed with too, for as long as a guess goes on
    for (uint32_t t = tick; t < c->ahead && t < room->unverified->from && t - tick <= c->guess; t++) {
        if (consensus_ran_otherwise(c, t, tick, p)) room->unverified->from = t;
    }
    return true;
}

// This machine's next input for the others to hear so (purr_session_next_input), whole. Those of closed ticks are left
// out: nobody can predict with them.
static const uint8_t *consensus_next_input(purr_client *c, uint32_t *tick, uint32_t *size)
{
    consensus_client *room = c->consensus;
    if (!c->welcomed || room->finished || !consensus_seats_shown(c)) return NULL;
    if (room->passed < c->heard_tick) room->passed = c->heard_tick;
    while (room->passed < room->sent) {
        *tick = room->passed++;
        const uint8_t *input = own_input(c, *tick, size);
        if (input && *size) return input;
    }
    return NULL;
}

// Gives `world` the input of `player` in `c->input`. Whether it has what a tick given none would have come to: only the
// world can say, as an input goes through the game's Sanitize on its way in, which may make another of the same bytes than
// is there since the last time, or of what's there already.
static bool consensus_give_same(purr_client *c, void *world, const uint32_t player)
{
    const purr_game *g = c->game;
    uint8_t *kept = c->scratch, *given = kept + g->input_size;
    if (g->world_input) g->world_input(world, player, kept);
    if (g->world_input && g->spend_input) g->spend_input(kept);
    g->set_input(world, purr_player_from_index((int32_t)player), c->input);
    if (!g->world_input) return false;
    g->world_input(world, player, given);
    return memcmp(kept, given, g->input_size) == 0;
}

// Gives a world about to run predicted tick `tick` what came of the others' inputs of it, and says whose that is. The
// ticks after it go on from them, as from any last input.
static uint64_t consensus_use_unverified(purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    consensus_unverified_tick *at = consensus_unverified_at(c->consensus, tick);
    if (!at) return 0;
    at->same = 0;
    for (uint32_t p = 0; at->came >> p; p++) {
        if (at->came & consensus_bit(p) && g->read_input(consensus_unverified_bytes(c, tick, p), at->sizes[p], c->input)
            && consensus_give_same(c, world, p)) at->same |= consensus_bit(p);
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

// The first predicted tick with news to run again for: a tick that closed meanwhile counts from the verified one
static uint32_t consensus_pending(const purr_client *c)
{
    const uint32_t from = c->consensus->unverified->from;
    return from < c->verified ? c->verified : from;
}

// The first predicted tick to run again for what came: UINT32_MAX for none, or none yet. Whoever sends them chooses when
// they come, so ticks run again for them once a tick at most, and as seldom as for the closed ticks on a machine that
// can't afford more. What waits goes with any other run (`runs`).
static uint32_t consensus_predict_from(purr_client *c, const bool runs)
{
    if (!consensus_has_unverified(c)) return UINT32_MAX;
    struct consensus_unverified *unverified = c->consensus->unverified;
    const uint32_t from = consensus_pending(c);
    if (from >= c->ahead) {
        unverified->from = UINT32_MAX;
        return UINT32_MAX;
    }
    const double since = c->now - unverified->ran_at;
    const double least = c->tick_rate ? ((double)rollback_afforded(c) - 0.1) / (double)c->tick_rate : 0.0;
    return runs || since < 0.0 || since >= least ? from : UINT32_MAX;
}

// The predicted ticks from `from` on run again, with all that came
static void consensus_predicted(purr_client *c, const uint32_t from)
{
    if (!consensus_has_unverified(c)) return;
    struct consensus_unverified *unverified = c->consensus->unverified;
    if (unverified->from == UINT32_MAX || from > consensus_pending(c)) return;
    unverified->from = UINT32_MAX;
    unverified->ran_at = c->now;
}

// `player` came or went with `tick`: what was said for them from there on isn't of who has the seat now
static void consensus_drop_unverified(consensus_client *room, const uint32_t player, const uint32_t tick)
{
    if (!room->unverified) return;
    room->unverified->wrong[player] = 0;
    room->unverified->ignored_until[player] = 0;
    for (uint32_t i = 0; i < CONSENSUS_AHEAD; i++) {
        consensus_unverified_tick *at = &room->unverified->ticks[i];
        if (!at->held || at->tick < tick) continue;
        at->came &= ~consensus_bit(player);
    }
}

// None of `player`'s are taken for a while, nor used where they came for ticks after `tick`
static void consensus_ignore_unverified(const purr_client *c, const uint32_t player, const uint32_t tick)
{
    struct consensus_unverified *unverified = c->consensus->unverified;
    unverified->wrong[player] = CONSENSUS_WRONG_MOST - CONSENSUS_WRONG; // The next wrong one is enough
    unverified->ignored_until[player] = tick + CONSENSUS_WRONG_TICKS;
    for (uint32_t i = 0; i < CONSENSUS_AHEAD; i++) {
        consensus_unverified_tick *at = &unverified->ticks[i];
        if (!at->held || at->tick <= tick) continue;
        at->came &= ~consensus_bit(player);
        if ((at->used & consensus_bit(player)) && at->tick < unverified->from) unverified->from = at->tick;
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
        if (!(at->came & consensus_bit(p))) continue;
        uint8_t *wrong = &room->unverified->wrong[p];
        if (at->sizes[p] == room->sizes[p] && !memcmp(consensus_unverified_bytes(c, tick, p), room->held[p], room->sizes[p])) {
            at->right |= consensus_bit(p);
            if (*wrong) --*wrong;
        } else if ((*wrong += CONSENSUS_WRONG) >= CONSENSUS_WRONG_MOST) {
            consensus_ignore_unverified(c, p, tick);
        }
    }
}

// Whether the others' inputs of a closed tick, which gives the world those of whom are in `changed`, are what it was
// predicted with: byte by byte where it gives one, and where it gives none, one that came to the same as none (the ticks
// before it stand, so it was given to this very world). No hash of the room's would catch a prediction kept by mistake.
static bool consensus_as_unverified(const purr_client *c, const uint32_t tick, const purr_player_set *changed)
{
    const consensus_client *room = c->consensus;
    const uint64_t others = changed->words ? changed->bits[0] & ~consensus_bit((uint32_t)c->player) : 0;
    if (!room->unverified) return !others;
    const consensus_unverified_tick *at = &room->unverified->ticks[tick % CONSENSUS_AHEAD];
    if (at->held && at->tick > tick) return false; // What it ran with is gone
    const uint64_t used = at->held && at->tick == tick ? at->used : 0;
    return !(others & ~(used & at->right)) && !(used & ~others & ~at->same);
}
