// Private to session.c, which includes it: how a server tells players the others' inputs before their ticks run. It holds
// each until its tick, which is as long as that player's connection needs for its inputs to come in time. They go in the
// datagrams it sends anyway, and in a few more where one would wait. The tick itself has every input all the same, as a
// datagram can be lost: what's told early only says what a player predicts (session_early.h).
#pragma once

#define EARLY_KEPT 256u         // Those a player who was told nothing for a while is told at most
#define EARLY_TOLD_MOST 32u     // ...and in a tick: a big match's ticks take most of what a connection has already
#define EARLY_SENDS_A_TICK 4.0  // Datagrams a tick that go for nothing else, at the most

typedef struct early_came {
    uint32_t player, tick;
} early_came_input;

// Whether the others guess a player's input of `tick`, which just came, by the one before it, and so needn't be told. In a
// game that guesses inputs its own way (predict_inputs) they never are.
static bool early_others_guess(const purr_server *s, const connection *c, const uint32_t tick)
{
    const purr_game *g = s->game;
    if (g->predict_inputs) return false;
    const uint32_t max = g->max_input_bytes, slot = tick % s->w.inputs;
    const uint8_t *input = c->inputs + (size_t)slot * max, *before = c->inputs + (size_t)s->w.inputs * max;
    uint32_t size = c->last_size; // What's left of the last one a tick had...
    if (tick > s->tick) { // ...or the one of the tick before, which waits as this one does
        const uint32_t at = (tick - 1u) % s->w.inputs;
        if (c->input_tick[at] != tick - 1u) return false;
        before = c->inputs + (size_t)at * max;
        size = c->input_size[at];
        if (g->spend_input) {
            if (!g->read_input(before, size, s->input)) return false;
            size = spent_input(g, s->input, s->packed);
            before = s->packed;
        }
    }
    return size && size == c->input_size[slot] && !memcmp(input, before, size);
}

// A player's input of a tick that hasn't run came, for the first time
static void early_came(purr_server *s, const connection *c, const uint32_t tick)
{
    if (!purr_game_hears_early(s->game) || early_others_guess(s, c, tick)) return;
    if (!s->early) s->early = purr_alloc_zeroed(EARLY_KEPT, sizeof *s->early);
    s->early[s->early_count++ % EARLY_KEPT] = (early_came_input){.player = (uint32_t)(c - s->connections), .tick = tick};
}

// Whose inputs each player may have, by the world the last tick left (purr_game.client_input_masks): a row of slots each,
// for those who are here alone, as a match can be for thousands
static void early_masks(purr_server *s, const uint8_t *allowed, const purr_player_id *recipients, const uint32_t count)
{
    if (!purr_game_hears_early(s->game)) return;
    s->early_masks++; // Nobody has a row of these yet
    if (!allowed || !count) return;
    const size_t size = count * ((size_t)s->players + 1u);
    if (size > s->early_allowed_room) {
        uint8_t *grown = realloc(s->early_allowed, size);
        if (!grown) purr_out_of_memory();
        s->early_allowed = grown;
        s->early_allowed_room = size;
    }
    memcpy(s->early_allowed, allowed, size);
    for (uint32_t i = 0; i < count; i++) {
        connection *c = &s->connections[purr_player_index(recipients[i])];
        c->early_row = i;
        c->early_masked = s->early_masks;
    }
}

// The input of the `at`th that came, where it still waits for its tick and `c` can be told it: NULL otherwise
static const uint8_t *early_input_for(const purr_server *s, const connection *c, const uint32_t at, early_came_input *came,
                                      uint32_t *size)
{
    *came = s->early[at % EARLY_KEPT];
    const connection *of = &s->connections[came->player];
    const uint32_t slot = came->tick % s->w.inputs;
    if (of == c || !of->used || came->tick < s->tick || of->input_tick[slot] != came->tick) return NULL;
    const purr_game *g = s->game;
    if (g->client_state && (g->client_input_masks || g->filter_client_inputs || g->filter_client_input)
        && (!s->early_masks || c->early_masked != s->early_masks
            || !s->early_allowed[(size_t)c->early_row * (s->players + 1u) + came->player])) return NULL;
    *size = of->input_size[slot];
    return of->inputs + (size_t)slot * g->max_input_bytes;
}

// From which of those that came on `c` was told none
static uint32_t early_from_for(const purr_server *s, const connection *c)
{
    return s->early_count - c->early_told > EARLY_KEPT ? s->early_count - EARLY_KEPT : c->early_told;
}

// Whether a datagram goes to `c` for what came alone
static bool early_waits(const purr_server *s, const connection *c)
{
    if (c->early_told == s->early_count || !c->greeted || c->catching_up) return false;
    if (s->now - c->server_sent_at < 0.99 / (EARLY_SENDS_A_TICK * (double)s->desc.tick_rate)) return false;
    if (c->early_tick == s->tick && c->early_in_tick >= EARLY_TOLD_MOST) return false;
    for (uint32_t at = early_from_for(s, c); at != s->early_count; at++) {
        early_came_input came;
        uint32_t size;
        if (early_input_for(s, c, at, &came, &size)) return true;
    }
    return false;
}

// Tells `c` what came since it was last told, at the end of a datagram, as far as there's room: how many ticks from the
// server's, whose, its size and it. (Never one of the server's own machine: it samples for a tick as it runs.)
static void early_tell(purr_server *s, connection *c, purr_writer *w)
{
    if (c->early_tick != s->tick) {
        c->early_tick = s->tick;
        c->early_in_tick = 0;
    }
    const bool hears = c->greeted && !c->catching_up;
    for (uint32_t at = early_from_for(s, c); hears && at != s->early_count && c->early_in_tick < EARLY_TOLD_MOST; at++) {
        early_came_input came;
        uint32_t size = 0;
        const uint8_t *input = early_input_for(s, c, at, &came, &size);
        if (!input) continue;
        const uint32_t ahead = came.tick - s->tick;
        if (w->size + varint_size(ahead) + varint_size(came.player) + varint_size(size) + size > w->capacity) break;
        purr_write_varint(w, ahead);
        purr_write_varint(w, came.player);
        purr_write_varint(w, size);
        purr_write_bytes(w, input, size);
        c->early_in_tick++;
    }
    c->early_told = s->early_count; // What there was no room for comes with its tick
}
