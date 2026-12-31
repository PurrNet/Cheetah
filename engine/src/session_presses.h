// Part of session.c: a press that reached the match too late.
//
// An input that comes after its tick has run is never used, by a server or in a room without one, and the tick says whose
// input it went on without. A button that was down in such inputs alone is a press the match never had. So its player's
// machine presses it again, for one tick, in the next input it samples: the match has it once, a little later than it was
// made. Only a closed tick's word counts, never a guess of what may have come, so none is there twice.
//
// It's pressed again only where the button is up in the input before and in the one after, or it would be part of
// another press. If the player presses right after it, that press begins an input later, as one does that was let go and
// made again between two samples (purr_button_sent). If the input it went into is late too, it's owed as before.
//
// Nothing here runs, and nothing is sent otherwise, until an input with a button down is late.

#define PRESS_SECONDS 1.0 // A press made longer ago isn't made again: it would answer something long gone
#define PRESSES_OWED 32u  // At once. Past it, the oldest is let go
#define PRESS_WAITS UINT32_MAX

typedef struct owed_press {
    uint32_t button; // Its number among the input's (purr_game.pressed)
    uint32_t made;   // The last tick the player had it down in
    uint32_t given;  // The tick it was pressed again in, PRESS_WAITS for none yet
} owed_press;

// Sets of buttons, a bit each
enum press_set {
    PRESS_OPEN,    // Down since a tick, and in no closed tick so far
    PRESS_SENT,    // Down in the last input sampled, as it was sent...
    PRESS_ONCE,    // ...and there for that one alone: the next has it up
    PRESS_PUT_OFF, // ...and up there, though the player had just pressed it: the next has it down
    PRESS_NOW,     // Room for an input's
    PRESS_WAS,
    PRESS_SETS,
};

typedef struct owed_presses {
    owed_press items[PRESSES_OWED]; // As they were made
    uint32_t count;
    uint32_t words; // Of a set
    uint64_t bits[];
} owed_presses;

static uint64_t *press_set_of(owed_presses *o, const enum press_set which)
{
    return o->bits + (size_t)which * o->words;
}

static uint64_t *press_read(const purr_game *g, owed_presses *o, const enum press_set into, const void *input)
{
    uint64_t *bits = press_set_of(o, into);
    memset(bits, 0, o->words * sizeof *bits);
    g->pressed(input, bits);
    return bits;
}

static bool press_in(const uint64_t *bits, const uint32_t button)
{
    return bits[button >> 6] >> (button & 63u) & 1u;
}

// What this machine's last input before `tick` had down. Not known, it may have been anything: all are
static uint64_t *press_before(purr_client *c, const enum press_set into, const uint32_t tick)
{
    owed_presses *o = c->presses;
    for (uint32_t back = 1; back <= c->w.inputs && back <= tick; back++) {
        uint32_t size;
        const uint8_t *own = own_input(c, tick - back, &size);
        if (own && c->game->read_input(own, size, c->input)) return press_read(c->game, o, into, c->input);
    }
    uint64_t *bits = press_set_of(o, into);
    memset(bits, 0xff, o->words * sizeof *bits);
    return bits;
}

static void presses_begin(purr_client *c)
{
    const uint32_t words = (c->game->presses + 63u) / 64u;
    c->presses = purr_alloc_zeroed(1, sizeof *c->presses + (size_t)PRESS_SETS * words * sizeof *c->presses->bits);
    c->presses->words = words;
}

static void presses_free(purr_client *c)
{
    free(c->presses);
    c->presses = NULL;
}

// Nothing is late any more, and the input after one that was pressed again is out
static void presses_rest(purr_client *c)
{
    owed_presses *o = c->presses;
    uint64_t any = o->count;
    for (uint32_t i = 0; i < o->words; i++) {
        any |= press_set_of(o, PRESS_OPEN)[i] | press_set_of(o, PRESS_ONCE)[i] | press_set_of(o, PRESS_PUT_OFF)[i];
    }
    if (!any) presses_free(c);
}

static void press_drop(owed_presses *o, const uint32_t i)
{
    memmove(o->items + i, o->items + i + 1u, (--o->count - i) * sizeof *o->items);
}

// The ticks before `end` closed without a word of whether this machine's inputs came: they may have, so nothing that was
// down in them is made again
static void press_untold(purr_client *c, const uint32_t end)
{
    owed_presses *o = c->presses;
    if (!o) return;
    memset(press_set_of(o, PRESS_OPEN), 0, o->words * sizeof *o->bits);
    for (uint32_t i = o->count; i-- > 0;) {
        if (o->items[i].given < end) press_drop(o, i);
    }
    presses_rest(c);
}

// Tick `tick` closed, `late` where it went on without the input this machine sampled for it. That's in c->input, which
// is another after this
static void press_closed(purr_client *c, const uint32_t tick, const bool late)
{
    const bool begins = !c->presses;
    if (begins && !late) return;
    if (begins) presses_begin(c);
    owed_presses *o = c->presses;
    uint64_t *open = press_set_of(o, PRESS_OPEN), *now = press_read(c->game, o, PRESS_NOW, c->input);
    for (uint32_t i = o->count; i-- > 0;) { // Those pressed again in it: the match has them, or they wait again
        owed_press *p = &o->items[i];
        if (p->given > tick) continue;
        if (p->given == tick) now[p->button >> 6] &= ~(UINT64_C(1) << (p->button & 63u));
        if (late && p->given == tick) p->given = PRESS_WAITS;
        else press_drop(o, i);
    }
    const uint64_t *was = late ? press_before(c, PRESS_WAS, tick) : NULL;
    for (uint32_t i = 0; i < o->words; i++) {
        for (uint64_t gone = open[i] & ~now[i]; gone; gone &= gone - 1u) { // Let go, and no tick had them
            if (o->count == PRESSES_OWED) press_drop(o, 0);
            o->items[o->count++] = (owed_press){i * 64u + (uint32_t)__builtin_ctzll(gone), tick - 1u, PRESS_WAITS};
        }
        // One that went on from a tick that had it is no press of its own
        open[i] = late ? now[i] & (open[i] | ~was[i]) : 0u;
    }
    if (begins) press_before(c, PRESS_SENT, c->sampled);
    presses_rest(c);
}

// The input sampled for `tick`, in c->input, takes the presses owed that it can
static void press_again(purr_client *c, const uint32_t tick)
{
    owed_presses *o = c->presses;
    if (!o) return;
    const purr_game *g = c->game;
    uint64_t *sent = press_set_of(o, PRESS_SENT), *once = press_set_of(o, PRESS_ONCE), *put_off = press_set_of(o, PRESS_PUT_OFF);
    uint64_t *next = press_set_of(o, PRESS_WAS), *now = press_read(g, o, PRESS_NOW, c->input);
    for (uint32_t i = 0; i < o->words; i++) {
        const uint64_t waits = once[i] & now[i];
        next[i] = (now[i] | put_off[i]) & ~waits;
        once[i] = put_off[i] & ~now[i];
        put_off[i] = waits;
    }
    const double most = PRESS_SECONDS * (double)c->tick_rate;
    for (uint32_t i = 0; i < o->count;) {
        owed_press *p = &o->items[i];
        if (p->given == PRESS_WAITS && (double)tick - (double)p->made > most) {
            press_drop(o, i);
            continue;
        }
        i++;
        if (p->given != PRESS_WAITS || press_in(sent, p->button) || press_in(next, p->button)) continue;
        p->given = tick;
        next[p->button >> 6] |= UINT64_C(1) << (p->button & 63u);
        once[p->button >> 6] |= UINT64_C(1) << (p->button & 63u);
    }
    for (uint32_t i = 0; i < o->words; i++) {
        sent[i] = next[i];
        now[i] ^= next[i];
    }
    g->press(c->input, now);
    presses_rest(c);
}
