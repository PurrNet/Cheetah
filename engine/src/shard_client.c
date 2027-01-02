#include "purr/shard_client.h"

#include <stdlib.h>
#include <string.h>

// See purr/shard_client.h. Its clients are by shard: the first, the root's,
// as it was made, and each other as its route asks for it, with the cookie
// the root gave this machine's player, so every shard takes it as that player.
// What local handlers hear (purr_client_desc.events) is its home's: each
// client records into a log of its own, and the home's goes on to the host's.
// An area it watches adds the shards whose regions are near it, which it
// finds in the map every shard's world has (purr_shard_game.regions).

#define FOLLOWS_MOST 64u // Shards a route names that it reads

// What's sent to the match for every machine to hear is in each shard's ticks:
// in those of the shard it was sent on (PURR_HEARD_TELLS), and as that told
// the others (PURR_HEARD_TOLD). It has a number of the shard that sent it, the
// same everywhere once it's confirmed, and a machine hears each number once.
// - What a region's code sent (PURR_HEARD_NEAR) is heard from whichever log
//   says it first: that region's where this machine follows it, as soon as its
//   tick runs. A log that starts later than another may have more to say
//   already, so what was heard is kept one by one.
// - The root's code's, and the engine's own (PlayerJoined, a singleton's
//   Changed), from the home's log alone, where they come in the order they
//   happened in, whichever shard sent them. What another log says of it
//   meanwhile is held: that shard may be the home next.
// - A region tells its own machines too what it tells the others of its last
//   few ticks, for one that came since: it never ran those, and may leave the
//   shard it was in before that is told.
//
// Handlers that hear a tick as predicted hear what a followed shard guessed,
// before it has a number: its tick and what it carries say which it is.
enum { ONE_GUESSED = 1u, ONE_SURE = 2u, ONE_SAID = 4u };
#define NO_NUMBER UINT32_MAX
#define ONES_TICKS 128u // How long each is kept for: far longer than one shard is told later than another
typedef struct one {
    uint32_t tick;   // The world's, it was sent in
    uint32_t what;   // Its event and what it carries, hashed
    uint32_t number; // NO_NUMBER while it's a guess
    uint32_t marks;  // Heard as predicted (ONE_GUESSED) and as verified (ONE_SURE), and said by the log of the shard
                     // that sent it (ONE_SAID): the next one alike there is another
} one;

// What was heard of what a shard sent of one kind: the home's alone, or near
enum { HEARD_ORDERED, HEARD_NEAR, HEARD_KINDS };
typedef struct heard_of {
    one *ones;
    uint32_t count, room;
    bool any;       // Of one with a number up to `number`, nothing is heard any more
    uint32_t number;
} heard_of;

typedef struct told_by {
    uint32_t ahead;  // The world's ticks before its server's first: a region that started later counts its own from 0
    uint32_t passed; // The world's tick its log was heard up to, as confirmed
    heard_of of[HEARD_KINDS];
    purr_event_log held; // What its log said that's heard from the home's alone
} told_by;

struct purr_shard_client {
    purr_shard_client_desc desc;
    purr_event_log *heard;  // The host's, or NULL
    purr_client **clients;  // By shard
    purr_event_log **logs;  // ...and what each heard, when the host hears
    told_by *told;          // ...of what one of them told all
    uint32_t newest;        // The world's tick a home of its confirmed the ones before of, the furthest any did
    uint32_t room;
    uint32_t home;
    uint32_t wanted; // The home its route last named
    uint32_t moves;
    uint32_t joins;
    uint64_t sent, received; // Over networks, by the clients of shards it left
    uint64_t cookie;
    purr_player_id player;
    bool watching;
    purr_shard_box watch;
    purr_shard_region *regions; // The map, as the home's world last said
    uint32_t region_room;
};

static void make_room(purr_shard_client *c, const uint32_t shard)
{
    if (shard < c->room) return;
    uint32_t room = c->room ? c->room : 8u;
    while (room <= shard) room *= 2u;
    purr_client **clients = realloc(c->clients, room * sizeof *clients);
    if (!clients) purr_out_of_memory();
    c->clients = clients;
    purr_event_log **logs = realloc(c->logs, room * sizeof *logs);
    if (!logs) purr_out_of_memory();
    c->logs = logs;
    told_by *told = realloc(c->told, room * sizeof *told);
    if (!told) purr_out_of_memory();
    c->told = told;
    memset(c->told + c->room, 0, (room - c->room) * sizeof *c->told);
    memset(c->clients + c->room, 0, (room - c->room) * sizeof *c->clients);
    memset(c->logs + c->room, 0, (room - c->room) * sizeof *c->logs);
    c->room = room;
}

// A client of `shard`, made as `d` says, hearing into a log of its own
static bool open_client(purr_shard_client *c, const uint32_t shard, purr_client_desc d, const double now)
{
    if (c->heard && !c->logs[shard]) {
        c->logs[shard] = purr_alloc_zeroed(1, sizeof *c->logs[shard]);
        c->logs[shard]->taken = c->heard->taken;
        c->logs[shard]->unconfirmed = c->heard->unconfirmed;
    }
    d.events = c->heard ? c->logs[shard] : NULL;
    c->clients[shard] = purr_client_create(&d, now);
    c->joins += c->clients[shard] != NULL;
    return c->clients[shard] != NULL;
}

void purr_shard_client_set_timeout(purr_shard_client *c, const uint32_t seconds)
{
    c->desc.client.timeout = seconds;
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->clients[i]) purr_client_set_timeout(c->clients[i], seconds);
    }
}

purr_shard_client *purr_shard_client_create(const purr_shard_client_desc *desc, const double now)
{
    if (!desc || !desc->client.game || !desc->client.game->shards) return NULL;
    purr_shard_client *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->desc = *desc;
    c->heard = desc->client.events;
    make_room(c, PURR_SHARD_ROOT);
    if (!open_client(c, PURR_SHARD_ROOT, desc->client, now)) {
        purr_shard_client_destroy(c);
        return NULL;
    }
    c->home = PURR_SHARD_ROOT;
    return c;
}

void purr_shard_client_destroy(purr_shard_client *c)
{
    if (!c) return;
    for (uint32_t i = 0; i < c->room; i++) {
        purr_client_destroy(c->clients[i]);
        if (c->logs[i]) purr_event_log_free(c->logs[i]);
        free(c->logs[i]);
        purr_event_log_free(&c->told[i].held);
        for (uint32_t k = 0; k < HEARD_KINDS; k++) free(c->told[i].of[k].ones);
    }
    free(c->clients);
    free(c->logs);
    free(c->told);
    free(c->regions);
    free(c);
}

void purr_shard_client_add_traffic(const purr_shard_client *c, uint64_t *sent, uint64_t *received)
{
    *sent += c->sent;
    *received += c->received;
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->clients[i]) purr_client_add_traffic(c->clients[i], sent, received);
    }
}

static bool connected(const purr_client *client)
{
    return client && purr_client_status_of(client).state == PURR_SESSION_CONNECTED;
}

// The world's tick a client has confirmed the ones before of
static uint32_t verified_tick(const purr_shard_client *c, const uint32_t shard)
{
    return c->clients[shard] ? purr_client_status_of(c->clients[shard]).verified_tick + c->told[shard].ahead : 0u;
}

// The world's tick of what a shard's log says
static uint32_t tick_of(const purr_shard_client *c, const uint32_t shard, const purr_heard *r)
{
    return r->tick + c->told[shard].ahead;
}

static void pass_heard(purr_shard_client *c);

// It stops following a shard
static void leave(purr_shard_client *c, const uint32_t shard)
{
    told_by *t = &c->told[shard];
    if (c->clients[shard]) purr_client_add_traffic(c->clients[shard], &c->sent, &c->received);
    purr_client_destroy(c->clients[shard]);
    c->clients[shard] = NULL;
    if (c->logs[shard]) purr_event_log_clear(c->logs[shard]);
    purr_event_log_clear(&t->held);
    t->passed = 0;
}

// A client of a shard its route names, as the same player
static void follow(purr_shard_client *c, const purr_shard_link link, const double now)
{
    make_room(c, link.shard);
    purr_client *client = c->clients[link.shard];
    if (client) {
        const purr_client_status status = purr_client_status_of(client);
        const bool lost = status.reason == PURR_DISCONNECT_TIMED_OUT || status.reason == PURR_DISCONNECT_SERVER_LEFT
                       || status.reason == PURR_DISCONNECT_ENDED;
        if (link.shard != c->home && status.state == PURR_SESSION_OFFLINE && lost) {
            // A needed neighbour can time out while home still works. Drop its
            // failed endpoint so reach can admit it again with the same cookie.
            // Leave it absent for this update: a session releases the previous
            // hosting admission before handing a replacement endpoint to us.
            leave(c, link.shard);
        }
        return;
    }
    if (!c->desc.reach) return;
    purr_client_desc d = c->desc.client;
    if (!c->desc.reach(c->desc.user, link.shard, link.match, &d.transport, &d.server)) return;
    d.cookie = c->cookie;
    (void)open_client(c, link.shard, d, now);
}

// What a TOLD record says: which shard told it, in which tick, by which message (purr_shard_told_id)
typedef struct told {
    uint32_t from, tick, number;
} told;

// `tick`: the world's, of the tick that heard it, close to the one that sent it, so that one's low bits say which it is
static told told_of(const purr_heard *r, const uint32_t tick)
{
    return (told){(uint32_t)(r->same >> 44), tick + (uint32_t)(int32_t)(int16_t)((uint32_t)(r->same >> 28) - tick),
                  (uint32_t)r->same & 0xFFFFFFFu};
}

// Whether message number `a` comes after `b`, of a shard's, whose numbers go round after PURR_HEARD_NUMBER
static bool after(const uint32_t a, const uint32_t b)
{
    return (int32_t)((a - b) << 4) > 0;
}

// What a record carries, hashed: `fields` is what it keeps of its fields' hash
static uint32_t what_of(const purr_heard *r, const uint32_t fields)
{
    return fields * 0x9E3779B1u ^ r->event;
}

// The one a record is about, of those kept: by its number, or as what a tick carried while one of the two has none
static one *find_one(const heard_of *of, const uint32_t tick, const uint32_t what, const uint32_t number)
{
    one *alike = NULL;
    for (uint32_t i = of->count; i-- > 0u;) {
        one *o = &of->ones[i];
        if (number != NO_NUMBER && o->number == number) return o;
        if (o->tick != tick || o->what != what) continue;
        if (number == NO_NUMBER ? !(o->marks & ONE_SAID) : o->number == NO_NUMBER) alike = o; // The first of several
    }
    return alike;
}

static one *add_one(heard_of *of, const uint32_t tick, const uint32_t what)
{
    if (of->count == of->room) {
        const uint32_t room = of->room ? of->room * 2u : 8u;
        of->ones = purr_realloc(of->ones, (size_t)of->room * sizeof *of->ones, (size_t)room * sizeof *of->ones);
        of->room = room;
    }
    of->ones[of->count] = (one){.tick = tick, .what = what, .number = NO_NUMBER};
    return &of->ones[of->count++];
}

static void pass_number(heard_of *of, const uint32_t number)
{
    if (number == NO_NUMBER || (of->any && !after(number, of->number))) return;
    of->any = true;
    of->number = number;
}

// Those long past go, and no log says them any more
static void drop_ones(const purr_shard_client *c, heard_of *of)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < of->count; i++) {
        const one o = of->ones[i];
        if (o.tick + ONES_TICKS >= c->newest) of->ones[kept++] = o;
        else pass_number(of, o.number);
    }
    of->count = kept;
}

// What becomes of a record for every machine, in `shard`'s log. HEARD_WHOLE: also by the handlers that hear a tick as
// predicted
typedef enum fate { DROPPED, HELD, HEARD, HEARD_WHOLE } fate;

static fate fate_of(purr_shard_client *c, const uint32_t shard, const purr_heard *r)
{
    const bool tells = (r->wants & PURR_HEARD_TELLS) != 0u, ordered = !(r->purr_pad & PURR_HEARD_NEAR);
    const uint32_t mark = r->as == PURR_HEARD_VERIFIED ? ONE_SURE : ONE_GUESSED;
    uint32_t from = shard, tick = tick_of(c, shard, r), number = NO_NUMBER, fields = purr_heard_fold(r->same);
    bool again = false; // Its own shard says it once more
    if (!tells) {
        const told m = told_of(r, tick);
        again = m.from == shard;
        if (again && mark == ONE_GUESSED) return DROPPED; // The numbers of what a tick guessed it sent aren't sure
        make_room(c, m.from);
        from = m.from;
        tick = m.tick;
        number = m.number;
        fields = r->purr_pad & ~PURR_HEARD_NEAR;
    } else if (mark == ONE_SURE) {
        number = r->purr_pad & PURR_HEARD_NUMBER; // Until then it's a guess as well
    }
    heard_of *of = &c->told[from].of[ordered ? HEARD_ORDERED : HEARD_NEAR];
    const uint32_t what = what_of(r, fields);
    const bool guessed = number == NO_NUMBER, holds = ordered && shard != c->home;
    if (!guessed && of->any && !after(number, of->number)) return DROPPED;
    if (guessed && tick + ONES_TICKS < c->newest) return DROPPED;
    one *o = find_one(of, tick, what, number);
    if (!o && guessed && holds) return HELD;
    if (!o) o = add_one(of, tick, what);
    if (!guessed) o->number = number;
    if (holds && !(o->marks & mark)) return HELD;
    if (tells) o->marks |= ONE_SAID;
    if (o->marks & mark) return DROPPED;
    o->marks |= mark;
    if (ordered && mark == ONE_SURE) pass_number(of, number); // Nothing older after it
    if (!again || o->marks & ONE_GUESSED) return HEARD;
    o->marks |= ONE_GUESSED;
    return HEARD_WHOLE;
}

// Whether a guess that's held turned out wrong: its shard confirmed that tick, without it
static bool guessed_wrong(const purr_shard_client *c, const uint32_t shard, const purr_heard *r)
{
    const uint32_t tick = tick_of(c, shard, r), what = what_of(r, purr_heard_fold(r->same));
    if (!(r->wants & PURR_HEARD_TELLS) || r->as == PURR_HEARD_VERIFIED || tick >= c->told[shard].passed) return false;
    const heard_of *of = &c->told[shard].of[HEARD_ORDERED];
    for (uint32_t i = 0; i < of->count; i++) {
        const one *o = &of->ones[i];
        if (o->tick == tick && o->what == what && o->number != NO_NUMBER) return false;
    }
    return true;
}

// Some event of a tick reads the tick's rows, which come after its events (purr_event_log_rows): by whom they're for
// (purr_heard.as), as what's heard as predicted and as confirmed may take turns
typedef struct rows_read { bool as[4]; } rows_read;

static bool *rows_of(rows_read *reads, const purr_heard *r) { return &reads->as[r->as & 3u]; }

// How long what a shard said waits for the home's word of it, in ticks
#define HELD_TICKS 1024u

// A record goes on to the host, as any other
static void pass(purr_event_log *to, const purr_event_log *from, const purr_heard *r, const uint8_t as)
{
    purr_event_log_copy(to, from, r, as);
    ((purr_heard *)(to->bytes + to->size - r->size))->purr_pad = 0;
}

// Of what a shard's log said to every machine and is held, what was heard since goes, and once that shard is the home
// what wasn't is heard
static void pass_held(purr_shard_client *c, const uint32_t shard)
{
    purr_event_log was = c->told[shard].held;
    if (!was.count) return;
    c->told[shard].held = (purr_event_log){0};
    purr_event_log keep = {0};
    const uint32_t now = verified_tick(c, shard);
    rows_read heard = {0}, held = {0};
    uint32_t at = 0;
    const purr_heard *before = NULL;
    for (const purr_heard *r; (r = purr_event_log_next(&was, &at)); before = r) {
        if (before && r->tick != before->tick) heard = held = (rows_read){0};
        if (r->event == PURR_HEARD_ROWS) {
            if (*rows_of(&held, r)) purr_event_log_copy(&keep, &was, r, r->as);
            if (*rows_of(&heard, r)) pass(c->heard, &was, r, r->as);
            continue;
        }
        const bool reads = (r->wants & PURR_HEARD_READS_ROWS) != 0u;
        const fate f = guessed_wrong(c, shard, r) ? DROPPED : fate_of(c, shard, r);
        // One the home never says, its world having come with that done: long past, it isn't news any more
        if (f == HELD && tick_of(c, shard, r) + HELD_TICKS >= now) {
            purr_event_log_copy(&keep, &was, r, r->as);
            *rows_of(&held, r) |= reads;
        } else if (f >= HEARD) {
            pass(c->heard, &was, r, r->as);
            *rows_of(&heard, r) |= reads;
        }
    }
    purr_event_log_free(&was);
    c->told[shard].held = keep;
}

// What each shard it follows heard goes on to the host, the home's first: the
// events its code sent, each where it ran, and what's for every machine once
// (told_by). What's available in each world (Shown and Hidden) is the home's
// alone: the frame works it out across every world it draws
// (purr_frame_shards), as an entity is in several at once.
static void pass_heard(purr_shard_client *c)
{
    if (!c->heard) return;
    // Each records once the host takes what's heard (purr_session_events), as the host's own log would
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->logs[i]) {
            c->logs[i]->taken = c->heard->taken;
            c->logs[i]->unconfirmed = c->heard->unconfirmed;
        }
        const purr_game *g = c->desc.client.game;
        const void *world = c->clients[i] && g->world_tick ? purr_client_verified_world(c->clients[i]) : NULL;
        if (world) c->told[i].ahead = (uint32_t)g->world_tick(world) - purr_client_status_of(c->clients[i]).verified_tick;
    }
    if (verified_tick(c, c->home) > c->newest) c->newest = verified_tick(c, c->home);
    pass_held(c, c->home);
    const uint32_t room = c->room; // What's told may come from a shard past it
    for (uint32_t n = 0; n <= room; n++) {
        const uint32_t i = n ? n - 1u : c->home;
        purr_event_log *log = c->logs[i];
        if (!log || (n && i == c->home)) continue;
        uint32_t at = 0;
        rows_read held = {0}, whole = {0}; // ...of what's held, or in `guesses`
        purr_event_log guesses = {0}; // What the handlers that hear a tick as predicted hear only now (HEARD_WHOLE)
        const purr_heard *before = NULL;
        for (const purr_heard *r; c->clients[i] && (r = purr_event_log_next(log, &at)); before = r) {
            if (before && r->tick != before->tick) held = whole = (rows_read){0};
            if (i != c->home && (r->wants & PURR_HEARD_AVAILABILITY)) continue;
            if (!(r->wants & (PURR_HEARD_TELLS | PURR_HEARD_TOLD))) {
                if (r->event == PURR_HEARD_ROWS && *rows_of(&held, r)) purr_event_log_copy(&c->told[i].held, log, r, r->as);
                if (r->event == PURR_HEARD_ROWS && *rows_of(&whole, r)) purr_event_log_copy(&guesses, log, r, PURR_HEARD_PREDICTED);
                purr_event_log_copy(c->heard, log, r, r->as);
                continue;
            }
            const fate f = fate_of(c, i, r);
            if (f >= HEARD) pass(c->heard, log, r, r->as);
            if (f == HEARD_WHOLE && r->wants & PURR_HEARD_PREDICTED) {
                pass(&guesses, log, r, PURR_HEARD_PREDICTED);
                *rows_of(&whole, r) |= (r->wants & PURR_HEARD_READS_ROWS) != 0u;
            }
            if (f != HELD) continue;
            purr_event_log_copy(&c->told[i].held, log, r, r->as);
            *rows_of(&held, r) |= (r->wants & PURR_HEARD_READS_ROWS) != 0u;
        }
        if (guesses.count) purr_event_log_take(c->heard, &guesses);
        purr_event_log_free(&guesses);
        purr_event_log_clear(log);
        if (c->clients[i]) c->told[i].passed = verified_tick(c, i);
        if (n) pass_held(c, i);
    }
    for (uint32_t i = 0; i < c->room; i++) {
        for (uint32_t k = 0; k < HEARD_KINDS; k++) drop_ones(c, &c->told[i].of[k]);
    }
}

// The shards whose regions are within the game's reach of the area it
// watches, added to `links` (`n` of them) where they aren't yet: how many
// there are then
static uint32_t add_watched(purr_shard_client *c, const void *world, purr_shard_link *links, uint32_t n)
{
    const purr_shard_game *api = c->desc.client.game->shards;
    const uint32_t count = api->regions(world, c->regions, c->region_room);
    if (count > c->region_room) {
        free(c->regions);
        c->region_room = count * 2u;
        c->regions = purr_alloc(c->region_room * sizeof *c->regions);
        (void)api->regions(world, c->regions, c->region_room);
    }
    for (uint32_t i = 0; i < count && n < FOLLOWS_MOST; i++) {
        const purr_shard_region *r = &c->regions[i];
        if (!purr_shard_box_near(&c->watch, &r->box, api->range, api->dims)) continue;
        bool named = false;
        for (uint32_t k = 0; k < n && !named; k++) named = links[k].shard == r->shard;
        if (!named) links[n++] = (purr_shard_link){r->shard, r->match};
    }
    return n;
}

// Its home's server ended under it while it follows another: a region merged
// into another ends once what it owned has gone there, which this machine's
// verified world, behind the server's by its corrections (a second, under
// visibility), may not show it yet. It plays on in the shard its route last
// named as its home, or else one it follows, or else it comes back in at the
// root, which every route reaches, and goes on from there.
static void outlive_home(purr_shard_client *c, const double now)
{
    purr_client *home = c->clients[c->home];
    if (!home || purr_client_status_of(home).state != PURR_SESSION_OFFLINE) return;
    const purr_disconnect_reason reason = purr_client_status_of(home).reason;
    if (reason != PURR_DISCONNECT_TIMED_OUT && reason != PURR_DISCONNECT_SERVER_LEFT && reason != PURR_DISCONNECT_ENDED) return;
    uint32_t next = c->wanted < c->room && c->wanted != c->home && connected(c->clients[c->wanted]) ? c->wanted : c->room;
    for (uint32_t i = 0; i < c->room && next == c->room; i++) {
        if (i != c->home && connected(c->clients[i])) next = i;
    }
    if (next == c->room && c->home != PURR_SHARD_ROOT && c->cookie) {
        follow(c, (purr_shard_link){PURR_SHARD_ROOT, 0u}, now);
        if (c->clients[PURR_SHARD_ROOT]) next = PURR_SHARD_ROOT;
    }
    if (next == c->room) return;
    pass_heard(c);
    leave(c, c->home);
    c->home = next;
    c->moves++;
}

void purr_shard_client_update(purr_shard_client *c, const double now)
{
    purr_clients_update(c->clients, c->room, now);
    outlive_home(c, now);
    purr_client *home = c->clients[c->home];
    if (!connected(home)) {
        pass_heard(c);
        return;
    }
    const purr_client_status status = purr_client_status_of(home);
    if (!c->cookie) {
        c->cookie = status.cookie;
        c->player = status.player;
    }
    const void *world = purr_client_verified_world(home);
    purr_shard_link links[FOLLOWS_MOST];
    uint32_t next_home = c->home;
    const uint32_t count = world ? c->desc.client.game->shards->route(world, c->player, &next_home, links, FOLLOWS_MOST) : 0u;
    uint32_t n = count < FOLLOWS_MOST ? count : FOLLOWS_MOST;
    if (c->watching && world) n = add_watched(c, world, links, n);
    for (uint32_t i = 0; i < n; i++) follow(c, links[i], now);
    pass_heard(c); // What the home heard up to now is the old home's
    if (!count) return; // No route for it yet: what it has, it keeps
    c->wanted = next_home;
    // Its home moves once it plays in the next one: then local code sees that one
    if (next_home != c->home && next_home < c->room && connected(c->clients[next_home])) {
        c->home = next_home;
        c->moves++;
    }
    // What each corrects of its views is its own entities' alone, but the home's
    for (uint32_t i = 0; i < c->room; i++) purr_client_set_beside(c->clients[i], i != c->home);
    // What neither its route nor the area it watches names goes, but its home
    for (uint32_t i = 0; i < c->room; i++) {
        if (!c->clients[i] || i == c->home) continue;
        bool named = false;
        for (uint32_t k = 0; k < n && !named; k++) named = links[k].shard == i;
        if (!named) leave(c, i);
    }
}

void purr_shard_client_rebuilt(purr_shard_client *c, const purr_game *game)
{
    c->desc.client.game = game;
}

uint32_t purr_shard_client_room(const purr_shard_client *c)
{
    return c->room;
}

purr_client *purr_shard_client_home(const purr_shard_client *c)
{
    return c->clients[c->home];
}

uint32_t purr_shard_client_home_shard(const purr_shard_client *c)
{
    return c->home;
}

purr_client *purr_shard_client_session(const purr_shard_client *c, const uint32_t shard)
{
    return shard < c->room ? c->clients[shard] : NULL;
}

uint32_t purr_shard_client_moves(const purr_shard_client *c)
{
    return c->moves;
}

uint32_t purr_shard_client_joins(const purr_shard_client *c)
{
    return c->joins;
}

void purr_shard_client_watch(purr_shard_client *c, const purr_shard_box *area)
{
    c->watching = area != NULL;
    if (area) c->watch = *area;
}

uint32_t purr_shard_client_views(const purr_shard_client *c, purr_view_worlds *out, uint32_t *shards, const uint32_t capacity)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < c->room; i++) {
        if (i == c->home || !connected(c->clients[i])) continue;
        const purr_view_worlds view = purr_client_view(c->clients[i]);
        if (!view.current) continue;
        if (n < capacity) {
            out[n] = view;
            shards[n] = i;
        }
        n++;
    }
    return n;
}

void purr_shard_client_mark_presented(purr_shard_client *c)
{
    for (uint32_t i = 0; i < c->room; i++) {
        if (i != c->home && connected(c->clients[i])) purr_client_mark_presented(c->clients[i]);
    }
}
