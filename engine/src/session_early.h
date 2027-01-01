// Private to session.c, which includes it. The others' inputs before their ticks run, as a match's server or a room's
// relay tells them in a game that hears them early (purr_game.early_inputs). They say what this machine predicts, and a
// confirmed tick that comes without them is made whole with them: it decides the match either way. What each way of
// playing says is in session_early_host.h and session_early_room.h.
#pragma once

#define EARLY_UNREAD 4u // Datagrams' for each tick it keeps, until the world they go on from is confirmed here
#define EARLY_MOST 64u // Inputs of a tick it keeps: a match of more players predicts with some of them

typedef struct early_input {
    uint32_t slot; // The player's
    uint16_t size;
    bool came; // It's there to predict with
    // Of each run of the predicted ticks (early_inputs.run):
    bool used[2];  // Its tick was predicted with it, the last time it was
    bool same[2];  // ...and would have had that very input with none given
    bool other[2]; // It was predicted with another one, that came before this one
} early_input;

// What a server's datagram said of ticks to come, as what differs from the inputs of the world before tick `base`
typedef struct early_unread {
    uint32_t base, size, capacity;
    uint8_t *data;
} early_unread;

typedef struct early_ran {
    bool ran;     // It was predicted: what the guesses did to the others' inputs in it is known
    bool changed; // `predict_inputs` changed some
    bool let_go;  // Some were taken to have let go: `gone` has whose
} early_ran;

typedef struct early_tick {
    uint32_t tick, count; // UINT32_MAX for none
    early_ran in[2]; // Each run of the predicted ticks
} early_tick;

struct early_inputs {
    uint32_t window, most, words; // Ticks, inputs a tick, and 64 slots a word of `gone`
    early_tick *ticks;
    early_input *inputs;
    uint8_t *bytes; // Of each input, as long as the game's longest
    uint8_t *input; // One of them, unpacked
    uint32_t run;     // Which of the two: the ticks in use, or the ones run beside them (session_anew.h)
    uint64_t *gone;   // Of the one, then of the other
    uint32_t from[2]; // The first predicted tick that ran with another input than came since: UINT32_MAX for none
    double ran_at[2]; // When ticks last ran again for what came
    early_unread *unread; // In the order they came
    uint32_t unread_count, unread_room;
};

static void early_free(purr_client *c)
{
    if (!c->early) return;
    free(c->early->ticks);
    free(c->early->inputs);
    free(c->early->bytes);
    free(c->early->input);
    free(c->early->gone);
    for (uint32_t i = 0; i < c->early->unread_room; i++) free(c->early->unread[i].data);
    free(c->early->unread);
    free(c->early);
    c->early = NULL;
}

// For the game and match as they are now: nothing came yet
static void early_start(purr_client *c)
{
    early_free(c);
    const purr_game *g = c->game;
    if (!purr_game_hears_early(g) || !c->w.inputs) return;
    struct early_inputs *early = c->early = purr_alloc_zeroed(1, sizeof *early);
    early->window = c->w.inputs;
    early->most = c->players < EARLY_MOST ? c->players : EARLY_MOST;
    early->words = (c->players + 63u) / 64u;
    early->ticks = purr_alloc_zeroed(early->window, sizeof *early->ticks);
    early->inputs = purr_alloc_zeroed((size_t)early->window * early->most, sizeof *early->inputs);
    early->bytes = purr_alloc_zeroed((size_t)early->window * early->most, g->max_input_bytes + 1u);
    early->input = purr_alloc_zeroed(1, (size_t)g->input_size + 1u);
    early->gone = purr_alloc_zeroed(2u * (size_t)early->window * early->words, sizeof *early->gone);
    early->from[0] = early->from[1] = UINT32_MAX;
    for (uint32_t i = 0; i < early->window; i++) early->ticks[i].tick = UINT32_MAX;
}

// What there is of a tick: NULL for none
static early_tick *early_at(const purr_client *c, const uint32_t tick)
{
    early_tick *at = c->early ? &c->early->ticks[tick % c->early->window] : NULL;
    return at && at->tick == tick ? at : NULL;
}

// The same, begun where there's none. Only of ticks from the verified one on, so no other they could take the place of is left
static early_tick *early_begin(purr_client *c, const uint32_t tick)
{
    early_tick *at = &c->early->ticks[tick % c->early->window];
    if (at->tick != tick) *at = (early_tick){.tick = tick};
    return at;
}

static early_input *early_inputs_of(const purr_client *c, const early_tick *at)
{
    return c->early->inputs + (size_t)(at->tick % c->early->window) * c->early->most;
}

static uint8_t *early_bytes(const purr_client *c, const early_input *in)
{
    return c->early->bytes + (size_t)(in - c->early->inputs) * c->game->max_input_bytes;
}

static early_input *early_of(const purr_client *c, const early_tick *at, const uint32_t slot)
{
    early_input *inputs = at ? early_inputs_of(c, at) : NULL;
    for (uint32_t i = 0; at && i < at->count; i++) if (inputs[i].slot == slot) return &inputs[i];
    return NULL;
}

// Whose inputs the predicted tick took to have let go
static uint64_t *early_gone(const purr_client *c, const uint32_t tick)
{
    const struct early_inputs *early = c->early;
    return early->gone + ((size_t)early->run * early->window + tick % early->window) * early->words;
}

// Gives what no code of the match reads of `slot`'s input of `tick` (purr_game.give_unread) to that tick as it was
// predicted, and to those after it, which went on from it: up to one that another input of theirs came for
static void give_unread_run(purr_client *c, const uint32_t tick, const uint32_t slot, const void *input)
{
    const purr_game *g = c->game;
    for (uint32_t t = tick; g->give_unread && t < c->ahead; t++) {
        const early_input *in = t > tick ? early_of(c, early_at(c, t), slot) : NULL;
        if (in && in->came) return;
        if (world_kept(c, t + 1u)) g->give_unread(world_at(c, t + 1u), slot, input);
    }
}

// ...in the ticks in use and in those that run beside them, which take their place (session_anew.h)
static void give_unread(purr_client *c, const uint32_t tick, const uint32_t slot, const void *input)
{
    give_unread_run(c, tick, slot, input);
    if (!c->game->give_unread || !anew_runs(c)) return;
    anew_turn(c);
    give_unread_run(c, tick, slot, input);
    anew_turn(c);
}

// The world that has what predicted tick `tick` ran with as `slot`'s input: the one after it, or, where that wasn't kept
// (predict_from), the first after it that was, if theirs only stayed from the one to the other. NULL: none says it.
static const void *early_ran_in(const purr_client *c, const uint32_t tick, const uint32_t slot)
{
    if (world_kept(c, tick + 1u)) return world_at(c, tick + 1u);
    if (c->game->spend_input) return NULL; // The next tick has none of its movement
    for (uint32_t t = tick; t < c->ahead; t++) {
        const early_tick *at = early_at(c, t);
        const early_ran *ran = at ? &at->in[c->early->run] : NULL;
        if (t >= c->let_go || t >= c->input_guessed || (ran && (ran->changed || ran->let_go))) return NULL;
        if (t > tick && early_of(c, at, slot)) return NULL;
        if (world_kept(c, t + 1u)) return world_at(c, t + 1u);
    }
    return NULL;
}

// Whether predicted tick `t` isn't what it would be had `slot`'s input of `tick`, which is in `early->input`, been there
static bool early_ran_otherwise(const purr_client *c, const uint32_t t, const uint32_t tick, const uint32_t slot)
{
    const purr_game *g = c->game;
    const early_tick *at = early_at(c, t);
    const early_ran *ran = at ? &at->in[c->early->run] : NULL;
    if (!ran || !ran->ran) return true;
    if (ran->let_go && (early_gone(c, t)[slot >> 6] >> (slot & 63u) & 1u)) return true;
    if (t != tick) return false;
    // The bytes alone don't say it: a guess that let a button go left no release for the tick to see
    const void *world = ran->changed || !g->world_input ? NULL : early_ran_in(c, tick, slot);
    if (!world) return true;
    g->world_input(world, slot, c->scratch);
    return memcmp(c->scratch, c->early->input, g->input_size) != 0;
}

// `slot`'s input of `tick`, which is in `early->input`, came: which of the predicted ticks have to run again for it. It's
// what the ticks after it are guessed with too, for as long as a guess goes on
static void early_news(purr_client *c, const uint32_t tick, const uint32_t slot)
{
    uint32_t *from = &c->early->from[c->early->run];
    for (uint32_t t = tick; t < c->ahead && t < *from && t - tick <= c->guess; t++) {
        if (!plays_near(c, t, slot)) break; // (Nor in the ticks after, which go on from it)
        if (early_ran_otherwise(c, t, tick, slot)) *from = t;
    }
}

// `slot`'s input of `tick` came. One that can't be what it says changes nothing: its tick says the same to everyone.
static void early_take(purr_client *c, const uint32_t tick, const uint32_t slot, const uint8_t *bytes, const uint32_t size)
{
    struct early_inputs *early = c->early;
    const purr_game *g = c->game;
    if (!early || !size || size > g->max_input_bytes || slot >= c->players || (int32_t)slot == c->player) return;
    if (tick < c->verified || tick - c->verified >= early->window || !g->read_input(bytes, size, early->input)) return;
    early_tick *at = early_begin(c, tick);
    early_input *in = early_of(c, at, slot);
    if (!in) {
        if (at->count == early->most) return;
        in = early_inputs_of(c, at) + at->count++;
        *in = (early_input){.slot = slot};
    }
    uint8_t *kept = early_bytes(c, in);
    if (in->came && in->size == size && !memcmp(kept, bytes, size)) return;
    memcpy(kept, bytes, size);
    in->size = (uint16_t)size;
    in->came = true;
    for (uint32_t run = 0; run < 2u; run++) { // A tick that ran with another one there ran without this one
        in->other[run] |= in->used[run];
        in->used[run] = false;
    }
    give_unread(c, tick, slot, early->input);
    early_news(c, tick, slot);
    if (!anew_runs(c)) return;
    anew_turn(c);
    early_news(c, tick, slot);
    anew_turn(c);
}

// A player came or went with `tick`: what there is of their number from there on isn't of who has it now
static void early_drop(purr_client *c, const uint32_t slot, const uint32_t tick)
{
    for (uint32_t i = 0; c->early && i < c->early->window; i++) {
        const early_tick *at = &c->early->ticks[i];
        early_input *in = at->tick != UINT32_MAX && at->tick >= tick ? early_of(c, at, slot) : NULL;
        if (in) in->came = false;
    }
}

// An input is as the match's own tick has it, where what a host takes back made it other than the world's (purr_session_rewind)
static void view_in_world(const purr_game *g, const void *world, const uint32_t tick, void *input)
{
    if (!g->view_time || !g->set_view_time || !g->world_tick) return;
    const int64_t shift = (int64_t)tick - (int64_t)g->world_tick(world);
    if (shift == 0) return;
    const purr_view_time view = g->view_time(input);
    if (!view.valid) return;
    const int64_t mapped = (int64_t)view.tick - shift;
    g->set_view_time(input, mapped >= 0 && mapped <= INT32_MAX
        ? (purr_view_time){(int32_t)mapped, view.alpha, true} : (purr_view_time){0});
}

// Gives `world` the input in `early->input`. Whether it has what a tick given none would have come to: only the world can
// say, as an input goes through the game's Sanitize on its way in, which may make another of the same bytes than is there
// since the last time, or of what's there already.
static bool early_give(purr_client *c, void *world, const uint32_t slot)
{
    const purr_game *g = c->game;
    uint8_t *kept = c->scratch, *given = kept + g->input_size;
    if (g->world_input) {
        g->world_input(world, slot, kept);
        clear_movement(g, kept);
    }
    g->set_input(world, purr_player_from_index((int32_t)slot), c->early->input);
    if (!g->world_input) return false;
    g->world_input(world, slot, given);
    return memcmp(kept, given, g->input_size) == 0;
}

// Gives a world about to run predicted tick `tick` what came of the others' inputs of it. The ticks after it go on from
// them, as from any last input.
static void early_use(purr_client *c, void *world, const uint32_t tick)
{
    early_tick *at = early_begin(c, tick);
    early_input *inputs = early_inputs_of(c, at);
    for (uint32_t i = 0; i < at->count; i++) {
        early_input *in = &inputs[i];
        const uint32_t run = c->early->run;
        in->other[run] = false;
        in->used[run] = in->came && c->game->read_input(early_bytes(c, in), in->size, c->early->input);
        if (!in->used[run]) continue;
        view_in_world(c->game, world, tick, c->early->input);
        in->same[run] = early_give(c, world, in->slot);
    }
}

// Whose input the tick was given
static void early_known(const purr_client *c, const uint32_t tick, purr_player_set *known)
{
    const early_tick *at = early_at(c, tick);
    const early_input *inputs = at ? early_inputs_of(c, at) : NULL;
    for (uint32_t i = 0; at && i < at->count; i++) if (inputs[i].used[c->early->run]) purr_players_add(known, inputs[i].slot);
}

// Whose input came for a tick so shortly before `tick` that it's still guessed to stay as it was
static void early_still_guessed(const purr_client *c, const uint32_t tick, purr_player_set *known)
{
    for (uint32_t back = 0; back <= c->guess && back <= tick && back < c->early->window; back++) {
        const early_tick *at = early_at(c, tick - back);
        const early_input *inputs = at ? early_inputs_of(c, at) : NULL;
        for (uint32_t i = 0; at && i < at->count; i++) if (inputs[i].came) purr_players_add(known, inputs[i].slot);
    }
}

// What the guesses did to the others' inputs in a predicted tick: whether `predict_inputs` changed any, and that all but
// those in `kept` were taken to have let go (NULL where nobody was)
static void early_guessed(purr_client *c, const uint32_t tick, const bool changed, const purr_player_set *kept)
{
    early_tick *at = early_begin(c, tick);
    at->in[c->early->run] = (early_ran){.ran = true, .changed = changed, .let_go = kept != NULL};
    uint64_t *gone = early_gone(c, tick);
    for (uint32_t i = 0; kept && i < c->early->words; i++) gone[i] = ~(i < kept->words ? kept->bits[i] : 0u);
}

// The first predicted tick with news to run again for: a tick confirmed meanwhile counts from the verified one. UINT32_MAX
// for none
static uint32_t early_from(const purr_client *c)
{
    if (!c->early) return UINT32_MAX;
    const uint32_t from = c->early->from[c->early->run];
    return from < c->verified ? c->verified : from;
}

static uint32_t rollback_afforded(const purr_client *c);

// The first predicted tick to run again for what came: UINT32_MAX for none, or none yet. Inputs can come several times a
// tick, so ticks run again for them once a tick at most, and as seldom as for the confirmed ticks on a machine that can't
// afford more. What waits goes with any other run (`runs`).
static uint32_t early_predict_from(purr_client *c, const bool runs)
{
    if (!c->early) return UINT32_MAX;
    const uint32_t from = early_from(c);
    if (from >= c->ahead) {
        c->early->from[c->early->run] = UINT32_MAX;
        return UINT32_MAX;
    }
    const double since = c->now - c->early->ran_at[c->early->run];
    const double least = c->tick_rate ? ((double)rollback_afforded(c) - 0.1) / (double)c->tick_rate : 0.0;
    return runs || since < 0.0 || since >= least ? from : UINT32_MAX;
}

// What a server's datagram ends with (early_tell). One that isn't one is dropped from there on.
static void early_hear(purr_client *c, purr_reader *r, const uint32_t server_tick)
{
    struct early_inputs *early = c->early;
    if (!early || r->failed || r->at >= r->size) return;
    if (packed_frame_inputs(c->game)) {
        if (server_tick < c->verified) return; // The world it goes on from is gone: what it says comes with its tick
        if (early->unread_count == early->unread_room) {
            // (More of them than ticks can wait for: the ticks it has come first, and what the rest say with theirs)
            if (early->unread_room >= EARLY_UNREAD * c->w.history) return;
            const uint32_t room = early->unread_room ? early->unread_room * 2u : 8u;
            early_unread *grown = realloc(early->unread, room * sizeof *grown);
            if (!grown) purr_out_of_memory();
            memset(grown + early->unread_room, 0, (room - early->unread_room) * sizeof *grown);
            early->unread = grown;
            early->unread_room = room;
        }
        const uint32_t size = r->size - r->at;
        early_unread *at = &early->unread[early->unread_count++];
        if (at->capacity < size) {
            free(at->data);
            at->data = purr_alloc(size + 64u);
            at->capacity = size + 64u;
        }
        memcpy(at->data, purr_read_bytes(r, size), size);
        at->base = server_tick;
        at->size = size;
        return;
    }
    while (!r->failed && r->at < r->size) {
        const uint32_t ahead = purr_read_varint(r), player = purr_read_varint(r), size = purr_read_varint(r);
        const uint8_t *bytes = purr_read_bytes(r, size);
        if (!bytes || player >= c->players || ahead >= early->window) return;
        early_take(c, server_tick + ahead, player, bytes, size);
    }
}

// The inputs one datagram told, now that the world they go on from is the confirmed one
static void early_read_one(purr_client *c, const uint8_t *data, const uint32_t size)
{
    const purr_game *g = c->game;
    uint8_t *before = c->scratch + 2u * (size_t)g->input_size, *input = before + g->input_size, *packed = input + g->input_size;
    purr_reader r = {data, size, 0, false};
    while (r.at < r.size) {
        const uint32_t ahead = purr_read_varint(&r);
        const purr_player_set whose = read_players(&r);
        if (r.failed || ahead >= c->early->window) return;
        purr_bits b = {(uint8_t *)data + r.at, r.size - r.at, 0, false};
        for (uint32_t i = 0; i < whose.words; i++) {
            for (uint64_t left = whose.bits[i]; left; left &= left - 1u) {
                const uint32_t slot = i * 64u + (uint32_t)__builtin_ctzll(left);
                if (slot >= c->players) return;
                g->world_input(world_at(c, c->verified), slot, before);
                g->read_input_delta_bits(&b, before, input);
                if (b.overflow) return;
                early_take(c, c->verified + ahead, slot, packed, g->write_input(input, packed, g->max_input_bytes));
            }
        }
        r.at += (b.bit + 7u) / 8u;
    }
}

// Reads what was told of the ticks from the verified one on. What goes on from a later world waits for it.
static void early_read(purr_client *c)
{
    struct early_inputs *early = c->early;
    if (!early || !early->unread_count) return;
    uint32_t kept = 0;
    for (uint32_t i = 0; i < early->unread_count; i++) {
        const early_unread one = early->unread[i];
        if (one.base == c->verified) early_read_one(c, one.data, one.size);
        if (one.base <= c->verified) continue;
        early->unread[i] = early->unread[kept]; // (Its room is another's)
        early->unread[kept++] = one;
    }
    early->unread_count = kept;
}

// A confirmed tick came without the inputs its server told before (early_shorten): kept until it's the next to run,
// unless it comes whole
static void early_brief_came(pending_frame *f, const uint32_t tick, const uint8_t *bytes, const uint32_t size)
{
    if (f->tick == tick && (f->data || f->brief)) return;
    drop_frame(f);
    f->tick = tick;
    f->brief = purr_alloc(FRAME_HASH_KEPT + size);
    f->brief_size = FRAME_HASH_KEPT + size;
    memset(f->brief, 0, FRAME_HASH_KEPT);
    memcpy(f->brief + FRAME_HASH_KEPT, bytes, size);
}

static void bits_copy(purr_bits *dst, const uint8_t *src, uint32_t src_bit, uint32_t count);

// Makes the next tick to run whole again, as its server has it, where it only came without what was told before. One that
// lacks an input it was told isn't made: the server sees it isn't had, and sends it whole.
static void early_fill(purr_client *c, pending_frame *f, const uint32_t tick)
{
    if (f->tick != tick || !f->brief) return;
    const purr_game *g = c->game;
    uint8_t *const brief = f->brief;
    f->brief = NULL;
    purr_reader r = {brief, f->brief_size, 8, false};
    const uint8_t parts = purr_read_u8(&r);
    const purr_player_set mask = read_players(&r);
    if (parts & FRAME_LATE) read_players(&r);
    const uint32_t head = r.at;
    const purr_player_set rest = read_players(&r);
    const uint32_t size = parts & FRAME_AFTER_INPUTS ? purr_read_varint(&r) : r.size - r.at;
    const uint8_t *packed = purr_read_bytes(&r, size);
    const early_tick *early = early_at(c, tick);
    bool ok = !f->data && early && packed && packed_frame_inputs(g) && (parts & FRAME_INPUTS)
        && !(parts & (FRAME_EVENTS | FRAME_REPAIR));
    const uint32_t capacity = ok ? size + (early->count + 1u) * g->max_input_bytes : 0u;
    purr_bits from = {(uint8_t *)packed, size, 0, false};
    purr_bits to = {ok ? purr_alloc(capacity + 1u) : NULL, capacity, 0, false};
    uint8_t *before = c->scratch, *input = before + g->input_size;
    for (uint32_t i = 0; ok && i < mask.words; i++) {
        for (uint64_t left = mask.bits[i]; ok && left; left &= left - 1u) {
            const uint32_t slot = i * 64u + (uint32_t)__builtin_ctzll(left);
            ok = slot <= c->players;
            if (!ok) break;
            g->world_input(world_at(c, tick), slot, before);
            if (purr_players_has(&rest, slot)) {
                const uint32_t at = from.bit;
                g->read_input_delta_bits(&from, before, input);
                if (!from.overflow) bits_copy(&to, packed, at, from.bit - at);
                ok = !from.overflow;
                continue;
            }
            const early_input *in = early_of(c, early, slot);
            ok = in && in->came && g->read_input(early_bytes(c, in), in->size, input);
            if (ok) g->write_input_delta_bits(input, before, &to);
        }
    }
    if (ok && !to.overflow && (from.bit + 7u) / 8u == size) {
        purr_writer w = {.grows = true};
        purr_write_bytes(&w, brief, head);
        const uint32_t n = purr_bits_end(&to);
        if (parts & FRAME_AFTER_INPUTS) purr_write_varint(&w, n);
        purr_write_bytes(&w, to.data, n);
        purr_write_bytes(&w, brief + r.at, r.size - r.at);
        purr_write_u8(&w, 1); // Its only piece came
        if (w.overflow) purr_out_of_memory();
        f->data = w.data;
        f->size = w.size - 1u;
        f->pieces = f->had = 1;
    }
    free(to.data);
    free(brief);
}

// The predicted ticks from `from` on run again, with all that came
static void early_predicted(purr_client *c, const uint32_t from)
{
    if (early_from(c) == UINT32_MAX || from > early_from(c)) return;
    c->early->from[c->early->run] = UINT32_MAX;
    c->early->ran_at[c->early->run] = c->now;
}
