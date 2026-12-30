// Private to session.c, which includes it: how a server tells players the others' inputs before their ticks run. It holds
// each until its tick, which is as long as that player's connection needs for its inputs to come in time. They go only in
// the datagrams it sends anyway: more of them brought nothing. What's told early says what a player predicts
// (session_early.h), and takes the place of one of the times each input goes: the last of the datagrams a tick goes in
// has it without what the player was told of it (early_shorten).
#pragma once

#define EARLY_KEPT 256u     // Those a player who was told nothing for a while is told at most
#define EARLY_TOLD_MOST 64u // ...and in a tick, which is what its machine keeps of one (EARLY_MOST)
#define EARLY_TICKS 8u      // The ticks to come whose inputs it knows a player was told
#define EARLY_BRIEFS 4u     // The newest ticks it has for a player without those

typedef struct early_came {
    uint32_t player, tick;
    uint32_t base; // The tick it's packed for, as what differs from the player's input in the world before it...
    uint32_t bits; // ...in how many, in its place of purr_server.early_bits: 0 where it doesn't pack
} early_came_input;

// What a player was told early, on its connection
typedef struct early_sent {
    struct {
        uint32_t tick;
        purr_player_set whose;
    } told[EARLY_TICKS];
    struct {
        uint32_t tick, size, capacity; // No bytes: that tick goes whole
        uint8_t *data;
    } briefs[EARLY_BRIEFS];
} early_sent;

// Those that wait for their tick, by it and then by player, and their bits one after another: what every player is told of
// them is a part of this
typedef struct early_ready {
    uint32_t tick, came; // As of which tick, and of how many that came. `stale`: something else changed since
    bool stale;
    uint32_t count;
    struct { uint32_t came, tick, player, at, bits; } of[EARLY_KEPT];
    uint8_t *data;
} early_ready;

static void early_stale(purr_server *s)
{
    if (s->early_ready) s->early_ready->stale = true;
}

static void early_ready_free(purr_server *s)
{
    if (s->early_ready) free(s->early_ready->data);
    free(s->early_ready);
    s->early_ready = NULL;
}

static void early_sent_free(connection *c)
{
    for (uint32_t i = 0; c->early_sent && i < EARLY_BRIEFS; i++) free(c->early_sent->briefs[i].data);
    free(c->early_sent);
    c->early_sent = NULL;
}

// What came of a player before tick `until` may not be what others were told: they have it from the ticks
static void early_unsure(purr_server *s, const uint32_t player, const uint32_t until)
{
    if (!s->early_sure) s->early_sure = purr_alloc_zeroed(s->players, sizeof *s->early_sure);
    if (s->early_sure[player] < until) s->early_sure[player] = until;
}

// Somebody else is at a connection, or nobody was: nothing was told there, and what came before of its player is another's
static void early_met(purr_server *s, connection *c)
{
    early_sent_free(c);
    early_stale(s);
    early_unsure(s, (uint32_t)(c - s->connections), s->tick + s->w.inputs);
}

// New code with another layout: what came, and what was told of it, was packed the old way
static void early_forget(purr_server *s)
{
    free(s->early);
    free(s->early_bits);
    early_ready_free(s);
    s->early = NULL;
    s->early_bits = NULL;
    s->early_count = 0;
    for (uint32_t p = 0; p < s->players; p++) {
        early_sent_free(&s->connections[p]);
        s->connections[p].early_told = 0;
        early_unsure(s, p, s->tick + s->w.inputs);
    }
}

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
    if (!s->early) {
        s->early = purr_alloc_zeroed(EARLY_KEPT, sizeof *s->early);
        s->early_bits = purr_alloc_zeroed(EARLY_KEPT, s->game->max_input_bytes + 1u);
    }
    s->early[s->early_count++ % EARLY_KEPT] = (early_came_input){.player = (uint32_t)(c - s->connections), .tick = tick,
                                                                .base = UINT32_MAX};
}

// ...and came again as something else, which is what its tick has
static void early_changed(purr_server *s, const connection *c, const uint32_t tick)
{
    if (!purr_game_hears_early(s->game)) return;
    const uint32_t player = (uint32_t)(c - s->connections);
    early_unsure(s, player, tick + 1u);
    early_stale(s);
    for (uint32_t i = 0; s->early && i < EARLY_KEPT; i++) {
        if (s->early[i].player == player && s->early[i].tick == tick) s->early[i].base = UINT32_MAX;
    }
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

// Whether one that came still waits for its tick
static bool early_waits(const purr_server *s, const early_came_input *came)
{
    const connection *of = &s->connections[came->player];
    return of->used && came->tick >= s->tick && of->input_tick[came->tick % s->w.inputs] == came->tick;
}

// Whose inputs `c` may have, a byte each: false where it may have none, and NULL in `allowed` for all
static bool early_allowed_for(const purr_server *s, const connection *c, const uint8_t **allowed)
{
    const purr_game *g = s->game;
    *allowed = NULL;
    if (!g->client_state || !(g->client_input_masks || g->filter_client_inputs || g->filter_client_input)) return true;
    if (!s->early_masks || c->early_masked != s->early_masks) return false;
    *allowed = s->early_allowed + (size_t)c->early_row * (s->players + 1u);
    return true;
}

// From which of those that came on `c` was told none
static uint32_t early_from_for(const purr_server *s, const connection *c)
{
    return s->early_count - c->early_told > EARLY_KEPT ? s->early_count - EARLY_KEPT : c->early_told;
}

static const uint8_t *early_input_came(const purr_server *s, const early_came_input *came, uint32_t *size)
{
    const connection *of = &s->connections[came->player];
    const uint32_t slot = came->tick % s->w.inputs;
    *size = of->input_size[slot];
    return of->inputs + (size_t)slot * s->game->max_input_bytes;
}

static uint8_t *early_bits_of(const purr_server *s, const early_came_input *came)
{
    return s->early_bits + (size_t)(came - s->early) * (s->game->max_input_bytes + 1u);
}

// Packs one as what differs from its player's input in the world the next tick starts from, which every player who may have
// it has the same of. Once a tick, for all of them. False where it can't be.
static bool early_pack(purr_server *s, early_came_input *came)
{
    if (came->base == s->tick) return came->bits != 0;
    const purr_game *g = s->game;
    came->base = s->tick;
    came->bits = 0;
    uint32_t size = 0;
    const uint8_t *bytes = early_input_came(s, came, &size);
    if (!canonical_input(g, bytes, size, s->input, s->packed)) return false;
    g->world_input(s->world, came->player, s->scratch);
    purr_bits b = {early_bits_of(s, came), g->max_input_bytes, 0, false};
    g->write_input_delta_bits(s->input, s->scratch, &b);
    if (!b.overflow) came->bits = b.bit;
    return came->bits != 0;
}

// `c` was told the inputs of `whose` for `tick`
static void early_note(const purr_server *s, connection *c, const uint32_t tick, const purr_player_set *whose)
{
    if (!c->early_sent) c->early_sent = purr_alloc_zeroed(1, sizeof *c->early_sent);
    const uint32_t at = tick % EARLY_TICKS;
    purr_player_set *told = &c->early_sent->told[at].whose;
    if (c->early_sent->told[at].tick != tick) {
        if (purr_players_any(told) && c->early_sent->told[at].tick >= s->tick) return; // Too far ahead: its tick has it
        memset(told->bits, 0, told->words * sizeof *told->bits);
        told->words = 0;
        c->early_sent->told[at].tick = tick;
    }
    for (uint32_t i = 0; i < whose->words; i++) told->bits[i] |= whose->bits[i];
    if (told->words < whose->words) told->words = whose->words;
}

static void bits_copy(purr_bits *dst, const uint8_t *src, uint32_t src_bit, uint32_t count);

static const early_ready *early_get_ready(purr_server *s)
{
    if (!s->early_count) return NULL;
    early_ready *ready = s->early_ready;
    if (ready && !ready->stale && ready->tick == s->tick && ready->came == s->early_count) return ready;
    const uint32_t room = EARLY_KEPT * (s->game->max_input_bytes + 1u);
    if (!ready) {
        ready = s->early_ready = purr_alloc_zeroed(1, sizeof *ready);
        ready->data = purr_alloc_zeroed(1, room);
    }
    ready->tick = s->tick;
    ready->came = s->early_count;
    ready->stale = false;
    ready->count = 0;
    for (uint32_t at = s->early_count > EARLY_KEPT ? s->early_count - EARLY_KEPT : 0u; at != s->early_count; at++) {
        early_came_input *came = &s->early[at % EARLY_KEPT];
        if (came->tick < s->tick || !early_waits(s, came) || !early_pack(s, came)) continue;
        uint32_t k = ready->count;
        while (k && (ready->of[k - 1u].tick > came->tick
                     || (ready->of[k - 1u].tick == came->tick && ready->of[k - 1u].player > came->player))) k--;
        if (k && ready->of[k - 1u].tick == came->tick && ready->of[k - 1u].player == came->player) k--; // The newer of two
        else memmove(ready->of + k + 1, ready->of + k, (ready->count++ - k) * sizeof *ready->of);
        ready->of[k].came = at;
        ready->of[k].tick = came->tick;
        ready->of[k].player = came->player;
    }
    purr_bits b = {ready->data, room, 0, false};
    for (uint32_t k = 0; k < ready->count; k++) {
        const early_came_input *came = &s->early[ready->of[k].came % EARLY_KEPT];
        ready->of[k].at = b.bit;
        ready->of[k].bits = came->bits;
        bits_copy(&b, early_bits_of(s, came), 0, came->bits);
    }
    return ready;
}

// ...of a handwritten game that doesn't pack inputs in bits: each whole, one after another
static void early_tell_whole(purr_server *s, connection *c, const uint8_t *allowed, purr_writer *w)
{
    for (uint32_t at = early_from_for(s, c); at != s->early_count && c->early_in_tick < EARLY_TOLD_MOST; at++) {
        const early_came_input *came = &s->early[at % EARLY_KEPT];
        if (&s->connections[came->player] == c || !early_waits(s, came) || (allowed && !allowed[came->player])) continue;
        uint32_t size = 0;
        const uint8_t *input = early_input_came(s, came, &size);
        const uint32_t ahead = came->tick - s->tick;
        if (w->size + varint_size(ahead) + varint_size(came->player) + varint_size(size) + size > w->capacity) break;
        purr_write_varint(w, ahead);
        purr_write_varint(w, came->player);
        purr_write_varint(w, size);
        purr_write_bytes(w, input, size);
        c->early_in_tick++;
    }
    c->early_told = s->early_count;
}

// Tells `c` what came since it was last told, at the end of a datagram, as far as there's room. By tick: how many from the
// server's it is, whose inputs, and those, a player's after the one before. (Never one of the server's own machine: it
// samples for a tick as it runs.)
static void early_tell(purr_server *s, connection *c, purr_writer *w)
{
    if (c->early_told == s->early_count) return;
    if (c->early_tick != s->tick) {
        c->early_tick = s->tick;
        c->early_in_tick = 0;
    }
    const uint8_t *allowed = NULL;
    const bool hears = c->greeted && !c->catching_up && early_allowed_for(s, c, &allowed);
    if (hears && !packed_frame_inputs(s->game)) {
        early_tell_whole(s, c, allowed, w);
        return;
    }
    const early_ready *ready = hears ? early_get_ready(s) : NULL;
    const uint32_t told = early_from_for(s, c), self = (uint32_t)(c - s->connections);
    c->early_told = s->early_count; // What there is no room for comes with its tick
    const uint32_t count = ready ? ready->count : 0u, most = EARLY_TOLD_MOST - c->early_in_tick;
    const uint32_t fresh = s->early_count - told, first = s->tick * EARLY_TOLD_MOST % fresh; // Where more came than go
    for (uint32_t k = 0; k < count;) {
        const uint32_t tick = ready->of[k].tick;
        purr_player_set whose = {0};
        struct { uint32_t at, bits; } runs[EARLY_TOLD_MOST];
        uint32_t run = 0, inputs = 0;
        for (; k < count && ready->of[k].tick == tick; k++) {
            const uint32_t player = ready->of[k].player, at = ready->of[k].came - told;
            if (player == self || at >= fresh || (allowed && !allowed[player])
                || (fresh > most && (at + fresh - first) % fresh >= most)) continue;
            purr_players_add(&whose, player);
            inputs++;
            if (run && runs[run - 1u].at + runs[run - 1u].bits == ready->of[k].at) {
                runs[run - 1u].bits += ready->of[k].bits;
                continue;
            }
            runs[run].at = ready->of[k].at;
            runs[run++].bits = ready->of[k].bits;
        }
        if (!inputs) continue;
        const uint32_t before = w->size;
        purr_write_varint(w, tick - s->tick);
        write_players(w, &whose);
        purr_bits b = {w->data + w->size, w->overflow ? 0u : w->capacity - w->size, 0, w->overflow};
        for (uint32_t i = 0; i < run; i++) bits_copy(&b, ready->data, runs[i].at, runs[i].bits);
        if (b.overflow) {
            w->size = before;
            w->overflow = false;
            return;
        }
        w->size += purr_bits_end(&b);
        early_note(s, c, tick, &whose);
        c->early_in_tick += inputs;
    }
}

// Keeps a tick's `frame` as `c` can do with where the whole one is lost: without the inputs it was told before, which its
// machine puts back (early_fill). `mask` has whose inputs are in it, `at` and `bits` where each is, `as_told` whose went into
// the tick as they came, and `allowed` which `c` may have after it (NULL for all).
static void early_shorten(purr_server *s, connection *c, const uint32_t tick, const uint8_t *frame, const uint32_t size,
                          const purr_player_set *mask, const purr_player_set *as_told, const uint8_t *allowed)
{
    early_sent *sent = c->early_sent;
    if (!sent || sent->told[tick % EARLY_TICKS].tick != tick || size - FRAME_HASH_KEPT > c->part || !mask->words) return;
    purr_reader r = {frame, size, 8, false};
    const uint8_t parts = purr_read_u8(&r);
    // (Who joins or leaves has another input before the tick's go in)
    if (!(parts & FRAME_INPUTS) || (parts & (FRAME_EVENTS | FRAME_REPAIR))) return;
    while (purr_read_u8(&r) & 0x80u) {} // `mask`
    if (parts & FRAME_LATE) while (purr_read_u8(&r) & 0x80u) {}
    const uint32_t head = r.at;
    const uint32_t packed_size = parts & FRAME_AFTER_INPUTS ? purr_read_varint(&r) : r.size - r.at;
    const uint8_t *packed = purr_read_bytes(&r, packed_size);
    if (!packed) return;
    const uint32_t *at = s->slot_at, *bits = s->slot_at + s->players + 1u;
    const purr_player_set *told = &sent->told[tick % EARLY_TICKS].whose;
    purr_player_set rest = *mask;
    purr_bits b = {s->frame + frame_capacity(s->game), frame_capacity(s->game), 0, false};
    uint32_t from = 0;
    bool any = false;
    for (uint32_t i = 0; i < mask->words && i < told->words && i < as_told->words; i++) {
        for (uint64_t left = mask->bits[i] & told->bits[i] & as_told->bits[i]; left; left &= left - 1u) {
            const uint32_t slot = i * 64u + (uint32_t)__builtin_ctzll(left);
            if (slot >= s->players || (allowed && !allowed[slot]) || (s->early_sure && tick < s->early_sure[slot])) continue;
            purr_players_remove(&rest, slot);
            bits_copy(&b, packed, from, at[slot] - from);
            from = at[slot] + bits[slot];
            any = true;
        }
    }
    if (!any) return;
    const uint32_t last = mask->words * 64u - 1u - (uint32_t)__builtin_clzll(mask->bits[mask->words - 1u]);
    bits_copy(&b, packed, from, at[last] + bits[last] - from);
    purr_writer w = {s->packet, PURR_NET_MTU, 0, false, false};
    purr_write_bytes(&w, frame, head);
    write_players(&w, &rest);
    const uint32_t kept = purr_bits_end(&b);
    if (parts & FRAME_AFTER_INPUTS) purr_write_varint(&w, kept);
    purr_write_bytes(&w, b.data, kept);
    purr_write_bytes(&w, frame + r.at, size - r.at);
    if (b.overflow || w.overflow || w.size >= size) return;
    if (sent->briefs[tick % EARLY_BRIEFS].capacity < w.size) {
        free(sent->briefs[tick % EARLY_BRIEFS].data);
        sent->briefs[tick % EARLY_BRIEFS].data = purr_alloc(w.size + 32u);
        sent->briefs[tick % EARLY_BRIEFS].capacity = w.size + 32u;
    }
    sent->briefs[tick % EARLY_BRIEFS].tick = tick;
    sent->briefs[tick % EARLY_BRIEFS].size = w.size;
    memcpy(sent->briefs[tick % EARLY_BRIEFS].data, w.data, w.size);
}

static bool early_has_brief(const connection *c, const uint32_t tick)
{
    return c->early_sent && c->early_sent->briefs[tick % EARLY_BRIEFS].tick == tick && c->early_sent->briefs[tick % EARLY_BRIEFS].size;
}

// A tick without what `c` was told of it, for the last of the datagrams it goes in unless it's shown lost: the only one on
// a connection that brings everything, as what it was told is there. NULL where it goes whole: in every other, as it can
// then be read whatever was lost before. (But where it goes in as many as can be, as the loss isn't known yet, every other
// one is without, until one is lost.) It went `sends` times, and goes once more: `again` for a copy, not for one lost.
static const uint8_t *early_brief(const connection *c, const uint32_t tick, const uint32_t sends, const bool again, uint32_t *size)
{
    const bool unknown = !c->loss_counted && !c->loss_lost && !c->loss_fresh;
    const bool without = c->reliable ? !sends : again && (sends + 1u >= c->frame_copies || (unknown && sends % 2u));
    if (!without || !early_has_brief(c, tick) || c->early_sent->briefs[tick % EARLY_BRIEFS].size - FRAME_HASH_KEPT > c->part) return NULL;
    *size = c->early_sent->briefs[tick % EARLY_BRIEFS].size;
    return c->early_sent->briefs[tick % EARLY_BRIEFS].data;
}
