// Private to session_consensus.h, which includes it: how a room's relay tells the others' inputs before their ticks close.
// What was told is left out of the tick that closes, so this keeps each input as it came, whether it can be predicted with
// (session_early.h) or not.
#pragma once

struct consensus_early {
    uint8_t *told; // As the relay told them, `most` bytes each, which grows. A tick's go as it closes
    uint32_t most;
    uint8_t sizes[CONSENSUS_AHEAD][CONSENSUS_PLAYERS]; // 0 for one it didn't
    // What this machine's last input leaves the others to guess the next one by. 0 bytes: they can't
    uint8_t left[CONSENSUS_INLINE];
    uint32_t left_size, left_tick;
    uint8_t row[CONSENSUS_PACKET]; // A closed tick as everyone has it, with what was left out of it here
};

static void consensus_early_free(consensus_client *room)
{
    if (room->early) free(room->early->told);
    free(room->early);
    room->early = NULL;
}

// For the game as it runs now: nothing can be predicted with yet
static void consensus_early_run(purr_client *c)
{
    if (!c->consensus->early) return;
    c->consensus->early->left_size = 0;
    early_start(c);
}

static void consensus_early_start(purr_client *c)
{
    consensus_early_free(c->consensus);
    c->consensus->early = purr_alloc_zeroed(1, sizeof *c->consensus->early);
    consensus_early_run(c);
}

static uint8_t *consensus_told(const consensus_client *room, const uint32_t tick, const uint32_t player)
{
    return room->early->told + ((size_t)(tick % CONSENSUS_AHEAD) * room->players + player) * room->early->most;
}

static void consensus_keep_told(consensus_client *room, const uint32_t tick, const uint32_t player, const uint8_t *data, const uint32_t n)
{
    struct consensus_early *early = room->early;
    if (n > early->most) {
        const uint32_t was = early->most;
        uint8_t *old = early->told;
        early->most = n <= 16u ? 16u : n <= 64u ? 64u : CONSENSUS_INLINE;
        early->told = purr_alloc_zeroed((size_t)CONSENSUS_AHEAD * room->players, early->most);
        for (uint32_t i = 0; was && i < CONSENSUS_AHEAD * room->players; i++)
            memcpy(early->told + (size_t)i * early->most, old + (size_t)i * was, was);
        free(old);
    }
    memcpy(consensus_told(room, tick, player), data, n);
    early->sizes[tick % CONSENSUS_AHEAD][player] = (uint8_t)n;
}

// Makes one that was told ready to predict with. One that can't be what it says changes nothing: the room goes on.
static void consensus_take_told_of(purr_client *c, const uint32_t tick, const uint32_t player)
{
    consensus_client *room = c->consensus;
    const uint32_t told = room->early->sizes[tick % CONSENSUS_AHEAD][player];
    if (!told || !c->welcomed || room->agreed || !(room->active & consensus_bit(player))) return;
    if (player >= room->seats || tick >= room->limit) return;
    if (!(room->rebuilt & consensus_bit(player)) || tick < room->rebuilt_from[player]) return; // Another build's
    uint8_t whole[CONSENSUS_INLINE];
    const uint32_t size = consensus_input_of(c, tick, player, consensus_told(room, tick, player), told, whole);
    if (size) early_take(c, tick, player, whole, size);
}

// Those told that couldn't be predicted with as they came: before this machine was in the match, for a seat that changed
// hands, or for a build that wasn't running yet
static void consensus_take_told(purr_client *c)
{
    if (!c->consensus->early || !c->heard_tick) return;
    for (uint32_t i = 0; i < CONSENSUS_AHEAD; i++) {
        for (uint32_t p = 0; p < c->consensus->players; p++) consensus_take_told_of(c, c->heard_tick + i, p);
    }
}

static bool consensus_hear_told(purr_client *c, const uint32_t tick, const uint32_t player, const uint8_t *data, const uint32_t n)
{
    if (!data || !n || n > c->consensus->inline_size || player >= c->consensus->players) return false;
    consensus_keep_told(c->consensus, tick, player, data, n);
    consensus_take_told_of(c, tick, player);
    return true;
}

// What the relay has of ticks that haven't closed: a group a tick, whose first byte says how far past the next one to close
// it is. Then how many and for each its seat, size and bytes, or a mask of the seats with their sizes and bytes in order. A
// last group of one can be without count and size.
static bool consensus_hear_early(purr_client *c, purr_reader *r)
{
    enum { AHEAD = 63, SEATS = 64, TO_THE_END = 128 };
    const consensus_client *room = c->consensus;
    if (r->at == r->size) return false;
    while (!r->failed && r->at < r->size) {
        const uint8_t head = purr_read_u8(r);
        const uint32_t tick = c->heard_tick + (head & AHEAD);
        if (head & TO_THE_END) {
            const uint32_t player = purr_read_u8(r), n = r->size - r->at;
            return !(head & SEATS) && consensus_hear_told(c, tick, player, purr_read_bytes(r, n), n);
        }
        uint64_t seats = head & SEATS ? consensus_mask(room, r) : 0;
        uint32_t count = head & SEATS ? 0 : purr_read_u8(r);
        if (r->failed || (!seats && !count)) return false;
        for (uint32_t p = 0; seats || count; p++) {
            if (count) {
                count--;
                p = purr_read_u8(r);
            } else {
                const bool has = seats & 1u;
                seats >>= 1;
                if (!has) continue;
            }
            const uint32_t n = purr_read_u8(r);
            if (!consensus_hear_told(c, tick, p, purr_read_bytes(r, n), n)) return false;
        }
    }
    return !r->failed;
}

// Whether the others guess this machine's input of `tick` by its last one, and so needn't be told before it closes. From
// here on they guess by this one. A game that guesses inputs its own way (predict_inputs) has them all told.
static bool consensus_others_guess(purr_client *c, const uint32_t tick, const uint8_t *input, const uint32_t n)
{
    const purr_game *g = c->game;
    struct consensus_early *early = c->consensus->early;
    if (!early || g->predict_inputs) return false;
    const bool guessed = early->left_size == n && tick == early->left_tick + 1u && !memcmp(early->left, input, n);
    early->left_tick = tick;
    if (!g->spend_input) {
        memcpy(early->left, input, n);
        early->left_size = n;
    } else {
        early->left_size = g->read_input(input, n, c->input) ? spent_input(g, c->input, early->left) : 0u;
    }
    return guessed;
}
