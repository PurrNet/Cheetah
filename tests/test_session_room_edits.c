#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/sha256.h"
#include "purr_test.h"

// What a developer changes of a Consensus room's match in an editor (purr_session_room_edit): several sessions in one
// room, whose relay is here. It closes a tick at a time with whatever commands came, and compares every machine's hash.

enum { ED_SEATS = 4, ED_TICKS = 1200, ED_ROW = 1100, ED_VALUES = 8, ED_LONG = 6000, ED_WORLD = 7000 };

typedef struct ed_world {
    uint32_t tick, seed, active, numbered;
    uint32_t sequence[ED_SEATS], score;
    uint32_t values[ED_VALUES]; // What's edited: each goes up by one a tick, so when an edit came shows for ever
    uint8_t text[ED_LONG];
} ed_world;

static void ed_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    memset(world, 0, sizeof(ed_world));
    ((ed_world *)world)->seed = seed;
}

static void ed_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ed_world *w = world;
    for (uint32_t i = 0; i < ED_VALUES; i++) w->values[i]++;
    w->tick++;
}

static void ed_events(void *world, const purr_jobs *jobs, purr_event_log *events)
{
    (void)events;
    ed_tick(world, jobs);
}

static void ed_copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(ed_world));
}

static uint64_t ed_hash(const void *world)
{
    uint8_t digest[32];
    purr_sha256_of(world, sizeof(ed_world), digest);
    purr_reader r = {digest, sizeof digest, 0, false};
    return purr_read_u64(&r);
}

static int32_t ed_time(const void *world)
{
    return (int32_t)((const ed_world *)world)->tick;
}

static void ed_numbered(void *world, purr_player_id player, uint32_t number)
{
    (void)player;
    ((ed_world *)world)->numbered |= 1u << (number - 1u);
}

static void ed_joined(void *world, purr_player_id player)
{
    ((ed_world *)world)->active |= 1u << purr_player_index(player);
}

static void ed_left(void *world, purr_player_id player)
{
    ((ed_world *)world)->active &= ~(1u << purr_player_index(player));
}

static bool ed_command_valid(const uint8_t *bytes, uint32_t n, uint32_t *channel)
{
    if (channel) *channel = 0;
    return n == 1 && *bytes < 10;
}

static uint32_t ed_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    (void)channel;
    return ((const ed_world *)world)->sequence[purr_player_index(player)];
}

static bool ed_command(void *world, purr_player_id player, uint32_t channel, uint32_t sequence, const uint8_t *bytes, uint32_t n)
{
    ed_world *w = world;
    if (n != 1 || sequence != ed_sequence(world, player, channel) + 1u) return false;
    w->sequence[purr_player_index(player)]++;
    w->score += *bytes;
    return true;
}

static uint8_t *ed_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    *size = ED_WORLD;
    uint8_t *bytes = calloc(1, *size);
    if (bytes) memcpy(bytes, world, sizeof(ed_world));
    return bytes;
}

static bool ed_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != ED_WORLD) return false;
    memcpy(world, bytes, sizeof(ed_world));
    return true;
}

static const uint8_t ed_build[32] = {0x51, 0x12, [31] = 0xB4};
static const purr_game ed_game = {
    .simulation = ed_build, .pure_start = true, .max_players = ED_SEATS,
    .world_size = sizeof(ed_world), .start = ed_start, .tick = ed_tick, .tick_events = ed_events, .hears_match_events = true,
    .hash_world = ed_hash, .copy_world = ed_copy, .world_tick = ed_time,
    .player_numbered = ed_numbered, .player_joined = ed_joined, .player_left = ed_left,
    .check_command = ed_command_valid, .command_sequence = ed_sequence, .command = ed_command,
    .pack_delta = ed_pack, .unpack_delta = ed_unpack,
};

// ---- A machine, and the relay ----

typedef struct ed_packet {
    struct ed_packet *next;
    uint32_t size;
    uint8_t bytes[];
} ed_packet;

typedef struct ed_said {
    uint8_t bytes[256];
    uint32_t size;
} ed_said;

typedef struct ed_seat {
    struct ed_room *room;
    purr_session *s;
    ed_packet *first, **last;
    ed_said said[64]; // Commands no tick closed with yet
    uint32_t waits, sent, closed, most_waiting;
    uint32_t asked, reports;
    bool live, comes, goes;
    bool silent; // It goes for saying nothing, so it still hears the room
    uint32_t applied, refused, heard; // What its `apply` did
} ed_seat;

typedef struct ed_row {
    uint8_t bytes[ED_ROW];
    uint32_t size;
    uint64_t hash;
    bool hashed;
} ed_row;

typedef struct ed_room {
    ed_seat seats[ED_SEATS];
    ed_row *rows;
    uint32_t ticks, active, seen, parted;
    uint8_t chain[32], chain_300[32];
    ed_world world_300;
    uint32_t closed_300[ED_SEATS], active_300, seen_300;
    uint32_t held;       // Ticks a command waits before it's closed
    uint32_t per_tick;   // Commands a tick takes, 16 of a real one's
    double now;
} ed_room;

static void ed_put(ed_seat *seat, const uint8_t *bytes, uint32_t size)
{
    ed_packet *p = malloc(sizeof *p + size);
    PURR_REQUIRE(p);
    *p = (ed_packet){.size = size};
    memcpy(p->bytes, bytes, size);
    *seat->last = p;
    seat->last = &p->next;
}

static void ed_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    ed_seat *seat = self;
    ed_room *room = seat->room;
    purr_reader r = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    if (kind == 0x11) {
        PURR_CHECK(purr_read_u32(&r) == ++seat->sent);
        PURR_REQUIRE(seat->waits < 64u && size - r.at <= sizeof seat->said->bytes);
        ed_said *said = &seat->said[seat->waits++];
        said->size = size - r.at;
        memcpy(said->bytes, r.data + r.at, said->size);
        if (seat->waits > seat->most_waiting) seat->most_waiting = seat->waits;
        PURR_CHECK(seat->waits <= 32u); // The relay ends the connection of one who has more
    } else if (kind == 0x13) {
        const uint32_t tick = purr_read_u32(&r);
        const uint64_t hash = purr_read_u64(&r);
        PURR_REQUIRE(tick < room->ticks);
        ed_row *row = &room->rows[tick];
        if (!row->hashed) row->hash = hash;
        row->hashed = true;
        if (row->hash != hash) room->parted++;
        seat->reports++;
    } else if (kind == 0x15) {
        seat->asked = purr_read_u32(&r) + 1u;
    }
}

static uint32_t ed_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    ed_seat *seat = self;
    ed_packet *p = seat->first;
    if (!p || p->size > capacity) return 0;
    *from = purr_loopback_address(1);
    memcpy(data, p->bytes, p->size);
    const uint32_t size = p->size;
    seat->first = p->next;
    if (!seat->first) seat->last = &seat->first;
    free(p);
    return size;
}

// An edit is a kind, the value it's of, and what to add to it. A kind of 1 is a long text, 2 is one no world takes
static bool ed_apply(void *user, void *world, const uint8_t *data, uint32_t size, purr_event_log *events)
{
    ed_seat *seat = user;
    ed_world *w = world;
    if (size == 6u && !data[0] && data[1] < ED_VALUES) {
        uint32_t add;
        memcpy(&add, data + 2, 4);
        w->values[data[1]] += add;
    } else if (data[0] == 1u && size == 1u + ED_LONG) {
        memcpy(w->text, data + 1, ED_LONG);
    } else {
        seat->refused++;
        return false;
    }
    seat->applied++;
    if (events) {
        purr_heard *event = purr_event_log_push(events, sizeof *event, 1);
        event->wants = PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED;
        event->handlers = 1;
    }
    return true;
}

static void ed_open(ed_room *room, uint32_t held)
{
    *room = (ed_room){.held = held, .per_tick = 16u, .now = 0.1, .rows = calloc(ED_TICKS, sizeof *room->rows)};
    for (uint32_t i = 0; i < ED_SEATS; i++) {
        room->seats[i].room = room;
        room->seats[i].last = &room->seats[i].first;
    }
}

static void ed_offer(ed_room *room, uint32_t slot, bool from_300)
{
    uint8_t out[256];
    purr_writer w = {out, sizeof out, 0, false, false};
    purr_write_u8(&w, 0x80);
    purr_write_u8(&w, 3);
    purr_write_u8(&w, ED_SEATS);
    purr_write_u8(&w, (uint8_t)slot);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, ED_TICKS);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, room->ticks);
    purr_write_bytes(&w, room->chain, 32);
    purr_write_u32(&w, from_300 ? 300u : 0u);
    uint8_t packed[ED_WORLD] = {0};
    if (from_300) {
        memcpy(packed, &room->world_300, sizeof room->world_300);
        purr_write_bytes(&w, room->chain_300, 32);
        purr_write_u64(&w, ed_hash(&room->world_300));
        purr_write_u8(&w, (uint8_t)room->active_300);
        purr_write_u8(&w, (uint8_t)room->seen_300);
        purr_write_u8(&w, (uint8_t)room->active_300); // All of them say it's this one, the first gives it
        purr_write_u8(&w, 0);
        for (uint32_t i = 0; i < ED_SEATS; i++) purr_write_u32(&w, room->closed_300[i]);
        uint8_t digest[32];
        purr_sha256_of(packed, sizeof packed, digest);
        purr_write_u32(&w, sizeof packed);
        purr_write_bytes(&w, digest, 32);
    }
    PURR_CHECK(!w.overflow);
    ed_put(&room->seats[slot], out, w.size);
    for (uint32_t at = 0; from_300 && at < sizeof packed; at += 1024u) {
        uint8_t chunk[9 + 1024];
        purr_writer c = {chunk, sizeof chunk, 0, false, false};
        const uint32_t left = (uint32_t)sizeof packed - at;
        purr_write_u8(&c, 0x86);
        purr_write_u32(&c, 300u);
        purr_write_u32(&c, at);
        purr_write_bytes(&c, packed + at, left < 1024u ? left : 1024u);
        ed_put(&room->seats[slot], chunk, c.size);
    }
}

static void ed_update(ed_room *room)
{
    room->now += 1.0 / 60.0;
    for (uint32_t i = 0; i < ED_SEATS; i++) if (room->seats[i].s) purr_session_update(room->seats[i].s, room->now);
}

// The room's next tick, with every command that waited long enough
static void ed_close(ed_room *room)
{
    PURR_REQUIRE(room->ticks < ED_TICKS);
    if (room->ticks == 300u) { // What a player who joins from here on may start with
        for (uint32_t i = 0; i < ED_SEATS; i++) room->closed_300[i] = room->seats[i].closed;
        memcpy(room->chain_300, room->chain, 32);
        room->active_300 = room->active;
        room->seen_300 = room->seen;
        for (uint32_t i = 0; i < ED_SEATS; i++) {
            if (!(room->active & 1u << i)) continue;
            for (uint32_t n = 0; n < 60u && purr_session_view(room->seats[i].s).verified_tick < 300u; n++) ed_update(room);
            const purr_view_worlds view = purr_session_view(room->seats[i].s);
            PURR_REQUIRE(view.verified && view.verified_tick == 300u);
            room->world_300 = *(const ed_world *)view.verified;
        }
    }
    ed_row *row = &room->rows[room->ticks];
    purr_writer w = {row->bytes, sizeof row->bytes, 0, false, false};
    purr_write_varint(&w, room->ticks);
    const uint32_t events_at = w.size;
    purr_write_u8(&w, 0);
    for (uint32_t i = 0; i < ED_SEATS; i++) {
        ed_seat *seat = &room->seats[i];
        if (!seat->comes && !seat->goes) continue;
        row->bytes[events_at]++;
        purr_write_u8(&w, seat->comes ? 0 : 1);
        purr_write_u8(&w, (uint8_t)i);
        room->active ^= 1u << i;
        room->seen |= 1u << i;
        seat->live = seat->comes || seat->silent;
        if (!seat->live) seat->waits = 0;
        seat->comes = seat->goes = seat->silent = false;
    }
    purr_write_u8(&w, (uint8_t)room->active); // Nobody has an input
    const uint32_t count_at = w.size;
    purr_write_u8(&w, 0);
    for (uint32_t i = 0; i < ED_SEATS; i++) {
        ed_seat *seat = &room->seats[i];
        uint32_t taken = 0;
        while ((room->active & 1u << i) && taken < seat->waits && row->bytes[count_at] < room->per_tick &&
               w.size + seat->said[taken].size + 8u <= sizeof row->bytes) {
            const ed_said *said = &seat->said[taken++];
            purr_write_u8(&w, (uint8_t)i);
            purr_write_varint(&w, ++seat->closed);
            purr_write_u8(&w, (uint8_t)said->size);
            purr_write_bytes(&w, said->bytes, said->size);
            row->bytes[count_at]++;
        }
        seat->waits -= taken;
        memmove(seat->said, seat->said + taken, seat->waits * sizeof *seat->said);
    }
    PURR_CHECK(!w.overflow);
    row->size = w.size;
    uint8_t joined[32 + ED_ROW];
    memcpy(joined, room->chain, 32);
    memcpy(joined + 32, row->bytes, row->size);
    purr_sha256_of(joined, 32 + row->size, room->chain);
    uint8_t packet[1 + ED_ROW] = {0x82};
    memcpy(packet + 1, row->bytes, row->size);
    room->ticks++;
    for (uint32_t i = 0; i < ED_SEATS; i++) if (room->seats[i].live) ed_put(&room->seats[i], packet, 1 + row->size);
    ed_update(room);
}

static void ed_play(ed_room *room, uint32_t ticks)
{
    for (uint32_t i = 0; i < ticks; i++) ed_close(room);
}

// Sends what `seat` asked for since `*served`, a page at a time
static void ed_pages(ed_room *room, ed_seat *seat, uint32_t *served)
{
    while (*served < room->ticks && seat->asked && *served < seat->asked - 1u + 128u) {
        const ed_row *row = &room->rows[*served];
        uint8_t packet[10 + ED_ROW];
        purr_writer w = {packet, sizeof packet, 0, false, false};
        purr_write_u8(&w, 0x81);
        purr_write_u8(&w, 1);
        purr_write_u64(&w, row->hash);
        purr_write_bytes(&w, row->bytes, row->size);
        ed_put(seat, packet, w.size);
        ++*served;
    }
}

// A machine takes the next seat, `as` an editor or a build. The room waits while it runs the ticks it missed, from the
// first or from the 300th on: false when it couldn't join
static bool ed_come(ed_room *room, uint32_t slot, purr_room_edits_as as, bool from_300)
{
    ed_seat *seat = &room->seats[slot];
    seat->s = purr_session_create(&(purr_session_desc){.game = &ed_game, .user = seat,
                                                       .edits = {.as = as, .apply = ed_apply, .user = seat}});
    purr_session_events(seat->s)->taken = true;
    const purr_transport network = {.self = seat, .send = ed_send, .receive = ed_receive};
    purr_session_join_consensus(seat->s, network, purr_loopback_address(1), NULL, room->now);
    purr_session_update(seat->s, room->now);
    ed_offer(room, slot, from_300);
    uint32_t served = from_300 ? 300u : 0u;
    seat->sent = seat->closed;
    for (uint32_t i = 0; room->ticks && i < 100u; i++) {
        purr_session_update(seat->s, room->now += 0.001);
        if (purr_session_status_of(seat->s).client.state == PURR_SESSION_OFFLINE) return false;
        if (served == room->ticks && seat->asked == room->ticks + 1u) break;
        ed_pages(room, seat, &served);
    }
    if (room->ticks) {
        PURR_CHECK(served == room->ticks && seat->asked == room->ticks + 1u);
        uint8_t more[38];
        purr_writer w = {more, sizeof more, 0, false, false};
        purr_write_u8(&w, 0x87);
        purr_write_u32(&w, room->ticks);
        purr_write_bytes(&w, room->chain, 32);
        purr_write_u8(&w, 1);
        ed_put(seat, more, w.size);
    }
    seat->comes = true;
    ed_close(room);
    return purr_session_status_of(seat->s).client.state == PURR_SESSION_CONNECTED;
}

static void ed_go(ed_room *room, uint32_t slot)
{
    ed_seat *seat = &room->seats[slot];
    purr_session_leave(seat->s);
    purr_session_destroy(seat->s);
    seat->s = NULL;
    seat->live = false;
    seat->goes = true;
    seat->asked = 0;
    while (seat->first) {
        ed_packet *next = seat->first->next;
        free(seat->first);
        seat->first = next;
    }
    seat->last = &seat->first;
}

static void ed_end(ed_room *room)
{
    PURR_CHECK(!room->parted);
    for (uint32_t i = 0; i < ED_SEATS; i++) if (room->seats[i].s) ed_go(room, i);
    free(room->rows);
}

static bool ed_add(ed_room *room, uint32_t slot, uint8_t value, uint32_t add)
{
    uint8_t data[6] = {0, value};
    memcpy(data + 2, &add, 4);
    return purr_session_room_edit(room->seats[slot].s, value, data, sizeof data);
}

static const ed_world *ed_verified(const ed_room *room, uint32_t slot)
{
    return purr_session_view(room->seats[slot].s).verified;
}

static uint32_t ed_value(const ed_room *room, uint32_t slot, uint32_t value)
{
    const ed_world *w = ed_verified(room, slot);
    return w->values[value] - w->tick;
}

static bool ed_waits(const ed_room *room, uint32_t slot)
{
    uint32_t size;
    return purr_session_room_edit_waits(room->seats[slot].s, 0, &size) != NULL;
}

// How many events its local handlers have heard, each as predicted and as confirmed at once
static uint32_t ed_heard(ed_room *room, uint32_t slot)
{
    purr_event_log *log = purr_session_events(room->seats[slot].s);
    const uint32_t count = log->count;
    for (uint32_t at = 0; at < log->size;) {
        const purr_heard *heard = (const purr_heard *)(log->bytes + at);
        at += heard->size;
        PURR_CHECK(heard->as == (PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED));
    }
    purr_event_log_clear(log);
    return count;
}

// ---- The tests ----

// Either editor's change is in both worlds after one tick, and heard once by each machine's local handlers
PURR_TEST(room_edits_are_in_every_world_after_the_same_tick)
{
    ed_room room;
    ed_open(&room, 0);
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 5);
    PURR_CHECK(purr_session_room_edits(room.seats[0].s, NULL) == PURR_ROOM_EDITS_OPEN); // On its own
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
    uint64_t without = 0;
    PURR_CHECK(purr_session_room_edits(room.seats[0].s, &without) == PURR_ROOM_EDITS_OTHERS && without == 2u);
    ed_play(&room, 5);
    for (uint32_t by = 0; by < 2; by++) {
        ed_heard(&room, 0);
        ed_heard(&room, 1);
        PURR_CHECK(purr_session_room_edits(room.seats[by].s, &without) == PURR_ROOM_EDITS_OPEN && !without);
        PURR_CHECK(ed_add(&room, by, (uint8_t)by, 1000u + by) && ed_waits(&room, by) && !ed_waits(&room, !by));
        ed_play(&room, 4);
        PURR_CHECK(ed_value(&room, 0, by) == 1000u + by && ed_value(&room, 1, by) == 1000u + by && !ed_waits(&room, by));
        PURR_CHECK(ed_heard(&room, 0) == 1 && ed_heard(&room, 1) == 1);
    }
    PURR_CHECK(room.seats[0].applied == 2 && room.seats[1].applied == 2);
    // An edit no world takes does nothing anywhere, and the room plays on
    const uint8_t none[] = {2, 0};
    PURR_CHECK(purr_session_room_edit(room.seats[0].s, 9, none, sizeof none));
    ed_play(&room, 4);
    PURR_CHECK(room.seats[0].refused == 1 && room.seats[1].refused == 1 && !ed_waits(&room, 0));
    PURR_CHECK(!purr_session_room_edit(room.seats[0].s, 9, none, 0));
    static const uint8_t vast[PURR_ROOM_EDIT_BYTES + 1u];
    PURR_CHECK(!purr_session_room_edit(room.seats[0].s, 9, vast, sizeof vast));
    PURR_CHECK(room.seats[0].reports == room.ticks);
    ed_end(&room);
}

// Whoever joins has every edit from before them: by the ticks, or in the world of a checkpoint
PURR_TEST(room_edits_reach_who_joins_later)
{
    for (uint32_t way = 0; way < 4; way++) {
        const bool from_300 = way >= 2;
        ed_room room;
        ed_open(&room, 0);
        PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
        PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
        ed_play(&room, 5);
        PURR_CHECK(ed_add(&room, 0, 0, 500));
        ed_play(&room, 340);
        PURR_CHECK(ed_add(&room, 1, 1, 700));
        ed_play(&room, 20);
        // Another editor, and then a development build
        PURR_REQUIRE(ed_come(&room, 2, way & 1u ? PURR_ROOM_EDITS_TAKEN : PURR_ROOM_EDITS_MADE, from_300));
        PURR_CHECK(room.seats[2].applied == (from_300 ? 1u : 2u));
        ed_play(&room, 10);
        for (uint32_t i = 0; i < 3; i++) PURR_CHECK(ed_value(&room, i, 0) == 500 && ed_value(&room, i, 1) == 700);
        uint64_t without = 0;
        PURR_CHECK(purr_session_room_edits(room.seats[0].s, &without) == (way & 1u ? PURR_ROOM_EDITS_OTHERS : PURR_ROOM_EDITS_OPEN));
        PURR_CHECK(without == (way & 1u ? 4u : 0u));
        PURR_CHECK(purr_session_room_edits(room.seats[2].s, NULL) == (way & 1u ? PURR_ROOM_EDITS_NONE : PURR_ROOM_EDITS_OPEN));
        PURR_CHECK(ed_add(&room, 0, 2, 9) == !(way & 1u) && !ed_add(&room, 2, 2, 9) == (way & 1u));
        ed_play(&room, 10);
        for (uint32_t i = 0; i < 3; i++) PURR_CHECK(ed_value(&room, i, 2) == (way & 1u ? 0u : 18u));
        if (way & 1u) { // The build goes, and they can again
            ed_go(&room, 2);
            ed_play(&room, 5);
            PURR_CHECK(ed_add(&room, 0, 2, 9));
            ed_play(&room, 5);
            PURR_CHECK(ed_value(&room, 0, 2) == 9 && ed_value(&room, 1, 2) == 9);
        }
        ed_end(&room);
    }
}

// A release build takes no such match from its first tick, and says why. From a checkpoint nothing says it was edited
PURR_TEST(room_edits_keep_a_release_build_out_of_the_match_that_has_them)
{
    ed_room room;
    ed_open(&room, 0);
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 5);
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_REFUSED, false)); // Nothing was edited yet
    ed_play(&room, 5);
    PURR_CHECK(!ed_add(&room, 0, 0, 5));
    ed_go(&room, 1);
    ed_play(&room, 5);
    PURR_CHECK(ed_add(&room, 0, 0, 5));
    ed_play(&room, 5);
    PURR_CHECK(!ed_come(&room, 2, PURR_ROOM_EDITS_REFUSED, false));
    const purr_session_status status = purr_session_status_of(room.seats[2].s);
    PURR_CHECK(status.client.reason == PURR_DISCONNECT_FAILED && strstr(status.client.message, "Inspector"));
    room.seats[2].comes = false;
    ed_end(&room);
}

// One on its way as a build joins counts nowhere: its sender lets go of it, and the match's own value stands
PURR_TEST(room_edits_on_their_way_as_a_build_joins_change_nothing)
{
    ed_room room;
    ed_open(&room, 0);
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 5);
    PURR_CHECK(ed_add(&room, 0, 0, 5));
    ed_update(&room); // It goes out, and the tick it's in has the build's join too
    PURR_CHECK(room.seats[0].waits == 1);
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_TAKEN, false));
    ed_play(&room, 30);
    PURR_CHECK(ed_waits(&room, 0) && !ed_value(&room, 0, 0)); // The build could be gone in a moment
    ed_play(&room, 200);
    PURR_CHECK(!ed_waits(&room, 0) && !ed_value(&room, 0, 0) && !ed_value(&room, 1, 0));
    ed_go(&room, 1);
    ed_play(&room, 10);
    PURR_CHECK(!ed_value(&room, 0, 0));
    PURR_CHECK(!room.seats[0].applied && !room.seats[1].applied);
    // An editor who joins says so at once, and what was on its way then counts a little later
    PURR_CHECK(ed_add(&room, 0, 0, 5));
    ed_update(&room);
    PURR_REQUIRE(ed_come(&room, 2, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 10);
    PURR_CHECK(!ed_waits(&room, 0) && ed_value(&room, 0, 0) == 5 && ed_value(&room, 2, 0) == 5);
    ed_end(&room);
}

// One the room heard nothing of for a while, as at a breakpoint, is out of the match until they're back, and says again
// at once that it's an editor: nobody could change anything until the next checkpoint otherwise
PURR_TEST(room_edits_go_on_as_soon_as_a_silent_player_is_back)
{
    ed_room room;
    ed_open(&room, 0);
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 5);
    for (uint32_t by = 0; by < 2; by++) {
        room.seats[1].goes = room.seats[1].silent = true;
        ed_play(&room, 3);
        PURR_CHECK(purr_session_room_edits(room.seats[0].s, NULL) == PURR_ROOM_EDITS_OPEN); // On its own
        PURR_CHECK(purr_session_room_edits(room.seats[1].s, NULL) != PURR_ROOM_EDITS_OPEN);
        PURR_CHECK(ed_add(&room, 0, 2, 30));
        ed_play(&room, 4);
        room.seats[1].comes = true;
        ed_play(&room, 4);
        for (uint32_t i = 0; i < 2; i++) PURR_CHECK(purr_session_room_edits(room.seats[i].s, NULL) == PURR_ROOM_EDITS_OPEN);
        PURR_CHECK(ed_add(&room, by, (uint8_t)by, 7));
        ed_play(&room, 4);
        for (uint32_t i = 0; i < 2; i++) PURR_CHECK(ed_value(&room, i, by) == 7 && ed_value(&room, i, 2) == 30u * (by + 1u));
    }
    PURR_CHECK(room.ticks < 300u);
    ed_end(&room);
}

// A value longer than a command goes in parts, over several ticks. Across a checkpoint it goes again, whole, as who
// starts there never had its first part: in at the same tick everywhere, and once
PURR_TEST(room_edits_longer_than_a_command_go_in_parts_and_never_across_a_checkpoint)
{
    static uint8_t data[1u + ED_LONG];
    data[0] = 1;
    for (uint32_t i = 0; i < ED_LONG; i++) data[1u + i] = (uint8_t)(i * 7u + 1u);
    for (uint32_t before = 0; before < 8; before++) {
        ed_room room;
        ed_open(&room, 0);
        PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
        PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
        ed_play(&room, 300u - before - room.ticks);
        PURR_CHECK(purr_session_room_edit(room.seats[0].s, 77, data, sizeof data));
        for (uint32_t i = 0; i < 40; i++) {
            if (i % 8u == 0) PURR_CHECK(purr_session_send_command(room.seats[0].s, (const uint8_t[]){1}, 1)); // The game's go on
            ed_close(&room);
        }
        PURR_CHECK(!ed_waits(&room, 0) && room.seats[0].applied == 1 && room.seats[1].applied == 1);
        PURR_CHECK(!memcmp(ed_verified(&room, 1)->text, data + 1, ED_LONG) && ed_verified(&room, 1)->score == 5);
        PURR_REQUIRE(ed_come(&room, 2, PURR_ROOM_EDITS_MADE, true));
        ed_play(&room, 5);
        PURR_CHECK(!memcmp(ed_verified(&room, 2)->text, data + 1, ED_LONG));
        ed_end(&room);
    }
}

// A value that's dragged goes as fast as the room takes it, the last one always, and never crowds out the game's
// commands. Two who drag the same one have the same in the end
PURR_TEST(room_edits_of_one_value_go_as_fast_as_the_room_takes_them)
{
    ed_room room;
    ed_open(&room, 0);
    room.per_tick = 3;
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 5);
    uint32_t sent = 0;
    for (uint32_t t = 0; t < 400; t++) {
        for (uint32_t i = 0; i < ED_VALUES; i++) PURR_CHECK(ed_add(&room, t % 2u, (uint8_t)i, 1));
        if (purr_session_send_command(room.seats[0].s, (const uint8_t[]){1}, 1)) sent++;
        ed_close(&room);
    }
    ed_play(&room, 60);
    PURR_CHECK(!ed_waits(&room, 0) && !ed_waits(&room, 1));
    PURR_CHECK(ed_verified(&room, 0)->score == sent && sent > 300u);
    PURR_CHECK(ed_value(&room, 0, 0) > 100u && ed_value(&room, 0, 0) == ed_value(&room, 1, 0));
    PURR_CHECK(room.seats[0].most_waiting <= 32u);
    // More at once than may wait is refused, and what was taken all goes
    uint32_t taken = 0;
    for (uint32_t i = 0; i < 2000; i++) {
        const uint8_t data[6] = {0, 7, 1};
        taken += purr_session_room_edit(room.seats[0].s, 1000u + i, data, sizeof data);
    }
    PURR_CHECK(taken == 1024u);
    const uint32_t had = ed_value(&room, 1, 7);
    ed_play(&room, 60);
    PURR_CHECK(!ed_waits(&room, 0) && ed_value(&room, 1, 7) == had + taken);
    ed_end(&room);
}

// A match with an edit in it is checked up to that tick, and says that the rest isn't the build's alone
PURR_TEST(room_edits_end_what_a_recording_can_say)
{
    ed_room room;
    ed_open(&room, 0);
    PURR_REQUIRE(ed_come(&room, 0, PURR_ROOM_EDITS_MADE, false));
    PURR_REQUIRE(ed_come(&room, 1, PURR_ROOM_EDITS_MADE, false));
    ed_play(&room, 20);
    const uint32_t before = room.ticks;
    PURR_CHECK(ed_add(&room, 0, 0, 5));
    ed_update(&room);
    ed_play(&room, 20);
    for (uint32_t edited = 0; edited < 2; edited++) {
        const uint32_t ticks = edited ? room.ticks : before;
        uint8_t *bytes = malloc((size_t)ticks * ED_ROW);
        uint32_t size = 0;
        for (uint32_t t = 0; t < ticks; t++) {
            memcpy(bytes + size, room.rows[t].bytes, room.rows[t].size);
            size += room.rows[t].size;
        }
        uint8_t digest[32];
        purr_sha256_of(bytes, size, digest);
        const purr_consensus_record record = {.simulation = ed_build, .digest = digest, .data = bytes, .size = size,
                                              .players = ED_SEATS, .seed = 87, .ticks = ticks, .rate = 60};
        ed_world world = {0};
        purr_consensus_playback play;
        PURR_REQUIRE(purr_consensus_playback_open(&play, &ed_game, &record, &world));
        uint64_t hash = 0;
        uint32_t ran = 0;
        int step;
        while ((step = purr_consensus_playback_next(&play, &hash)) > 0) PURR_CHECK(hash == room.rows[ran++].hash);
        PURR_CHECK(ran == before && step == (edited ? -1 : 0) && play.changed == (edited != 0));
        purr_consensus_playback_close(&play);
        free(bytes);
    }
    ed_end(&room);
}
