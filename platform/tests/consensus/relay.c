#include "relay.h"
#include "purr/sha256.h"

#include <stdlib.h>
#include <string.h>

// Match session.c's input and history windows at the fixture's rate. A slot can refill
// both queues twice per interval, including retransmissions. Membership is transport-owned.
enum {
    INPUTS = CR_RATE + 8,
    PENDING = 32,
    HISTORY = CR_RATE * 4,
    ARRIVALS = 2 * (INPUTS + PENDING)
};

_Static_assert((CR_LARGE_BYTES + CR_PART - 1) / CR_PART < 32, "upload parts must fit the receipt mask");

typedef struct transfer {
    uint32_t number, sequence, size, started, received;
    uint8_t *bytes;
    uint32_t reservation;
} transfer;

typedef struct slot {
    uint32_t connection, applied, arrivals;
    cr_payload inputs[INPUTS], commands[PENDING];
    transfer upload;
    uint8_t *borrowed;
    uint32_t borrowed_size;
} slot;

typedef struct closed_tick {
    uint32_t active;
    cr_reports reports;
} closed_tick;

struct cr_relay {
    uint32_t now, tick, active, cursor;
    uint32_t event_count, dispute, downloads, reservations;
    cr_event events[2 * CR_PLAYERS];
    slot players[CR_PLAYERS];
    closed_tick history[HISTORY];
};

cr_relay *cr_create(void)
{
    cr_relay *room = calloc(1, sizeof *room);
    if (room) room->dispute = UINT32_MAX;
    return room;
}

void cr_destroy(cr_relay *room)
{
    if (!room) return;
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        free(room->players[p].upload.bytes);
        free(room->players[p].borrowed);
    }
    free(room);
}

size_t cr_room_bytes(void) { return sizeof(cr_relay); }

size_t cr_upload_bytes(const cr_relay *room)
{
    size_t bytes = 0;
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        const slot *s = &room->players[p];
        bytes += s->upload.size + s->borrowed_size;
    }
    return bytes;
}

static void discard(slot *s)
{
    transfer *u = &s->upload;
    free(u->bytes);
    *u = (transfer){.number = u->number}; // Never join an old part to a new attempt.
}

static bool complete(const transfer *u)
{
    const uint32_t parts = (u->size + CR_PART - 1u) / CR_PART;
    return u->received == (1u << parts) - 1u;
}

// Only this sender's sequence is reserved while its parts arrive. The first accepted
// part fixes the size and identity. No duplicate can overwrite bytes or advance coverage.
static bool take_part(slot *s, const cr_arrival *a, uint32_t tick)
{
    const cr_upload *part = &a->upload;
    if (a->payload.size || !part->number || !part->data ||
        part->size <= CR_INLINE_LIMIT || part->size > CR_LARGE_BYTES ||
        part->index >= (part->size + CR_PART - 1u) / CR_PART) return false;
    const uint32_t offset = part->index * CR_PART;
    const uint32_t left = part->size - offset;
    if (part->length != (left < CR_PART ? left : CR_PART)) return false;
    transfer *u = &s->upload;
    if (!u->bytes) {
        if (part->number <= u->number) return false;
        uint8_t *bytes = malloc(part->size);
        if (!bytes) return false;
        *u = (transfer){.number = part->number, .sequence = a->sequence, .size = part->size,
                        .started = tick, .bytes = bytes};
    }
    const uint32_t bit = 1u << part->index;
    if (part->number != u->number || part->size != u->size ||
        a->sequence != u->sequence || (u->received & bit)) return false;
    memcpy(u->bytes + offset, part->data, part->length);
    u->received |= bit;
    return true;
}

static bool membership(cr_relay *room, const cr_arrival *a, slot *s)
{
    const uint32_t bit = 1u << a->player;
    const bool present = (room->active & bit) != 0;
    if (a->payload.size || present == (a->kind == CR_JOIN)) return false;
    room->active ^= bit;
    if (a->kind == CR_LEAVE) {
        // Pending data belongs to this connection. The applied sequence belongs to the player.
        memset(s->inputs, 0, sizeof s->inputs);
        memset(s->commands, 0, sizeof s->commands);
        discard(s);
        s->connection++;
        s->upload.number = 0;
        // Joining and leaving between deadlines cancels the join. At most a leave and
        // a subsequent join remain per slot, in arrival order even across other events.
        for (uint32_t i = room->event_count; i-- > 0;) {
            if (room->events[i].player != a->player) continue;
            room->event_count--;
            memmove(&room->events[i], &room->events[i + 1], (room->event_count - i) * sizeof(cr_event));
            return true;
        }
    }
    room->events[room->event_count++] = (cr_event){a->kind, a->player};
    return true;
}

bool cr_submit(cr_relay *room, const cr_arrival *a)
{
    if (a->player >= CR_PLAYERS || a->at < room->now || a->at / CR_STEP != room->tick) return false;
    room->now = a->at;
    slot *s = &room->players[a->player];
    if (s->connection != a->connection) return false;
    if (a->kind == CR_JOIN || a->kind == CR_LEAVE) return membership(room, a, s);
    if (!(room->active & (1u << a->player)) || s->arrivals >= ARRIVALS) return false;
    s->arrivals++;
    cr_payload *to;
    if (a->kind == CR_INPUT) {
        // No two live ticks can alias. The last accepted sample before close wins.
        if (a->tick < room->tick || a->tick - room->tick >= INPUTS) return false;
        to = &s->inputs[a->tick % INPUTS];
    } else if (a->kind == CR_COMMAND || a->kind == CR_UPLOAD) {
        if (a->sequence <= s->applied || a->sequence - s->applied > PENDING) return false;
        to = &s->commands[(a->sequence - 1u) % PENDING];
        if (to->size) return false; // The first copy of a command wins, even across a gap.
        if (a->kind == CR_UPLOAD) return take_part(s, a, room->tick);
        if (s->upload.sequence == a->sequence) return false;
    } else return false;
    if (!a->payload.size || a->payload.size > CR_BYTES) return false;
    to->size = a->payload.size;
    memcpy(to->data, a->payload.data, to->size);
    return true;
}

static void release(cr_payload *out, cr_payload *pending)
{
    out->size = pending->size;
    memcpy(out->data, pending->data, pending->size);
    pending->size = 0;
}

// Number eligible uploads privately on their first round-robin visit. Only the oldest
// reservation from an earlier tick can dispatch. An inline sender can keep resetting
// the scan order, but a new upload can never take another sender's place in line.
static bool ready(cr_relay *room, slot *s, uint32_t oldest)
{
    transfer *u = &s->upload;
    if (!u->bytes || u->sequence != s->applied + 1u || !complete(u)) return false;
    if (!u->reservation) u->reservation = ++room->reservations;
    return u->reservation == oldest;
}

static void dispatch(cr_relay *room, cr_frame *frame, uint32_t oldest)
{
    // One command per visit. Resume after the last sender next tick, even if the
    // budget ended exactly on that sender or there are holes in the roster.
    uint32_t skipped = 0;
    while (frame->command_count < CR_COMMANDS && skipped < CR_PLAYERS) {
        const uint32_t p = room->cursor;
        room->cursor = (p + 1u) % CR_PLAYERS;
        slot *s = &room->players[p];
        cr_payload *next = &s->commands[s->applied % PENDING];
        if (!next->size && !ready(room, s, oldest)) {
            skipped++;
            continue;
        }
        cr_command *cmd = &frame->commands[frame->command_count++];
        cmd->player = p;
        cmd->sequence = ++s->applied;
        if (next->size) release(&cmd->payload, next);
        else {
            s->borrowed = s->upload.bytes;
            s->borrowed_size = s->upload.size;
            s->upload = (transfer){.number = s->upload.number};
            cmd->attachment = (cr_attachment){.number = ++room->downloads, .size = s->borrowed_size,
                                               .data = s->borrowed};
            purr_sha256_of(s->borrowed, s->borrowed_size, cmd->attachment.digest);
        }
        skipped = 0;
    }
}

bool cr_close(cr_relay *room, uint32_t now, cr_frame *out)
{
    if (now < room->now || now / CR_STEP <= room->tick) return false;
    room->now = now;
    uint32_t oldest = 0;
    *out = (cr_frame){.tick = room->tick, .active = room->active, .event_count = room->event_count};
    memcpy(out->events, room->events, room->event_count * sizeof(cr_event));
    room->event_count = 0;
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        slot *s = &room->players[p];
        if (s->borrowed) {
            free(s->borrowed);
            s->borrowed = NULL;
            s->borrowed_size = 0;
        }
        transfer *u = &s->upload;
        if (u->bytes && room->tick - u->started + 1u >= HISTORY && !complete(u)) discard(s);
        if (u->reservation && (!oldest || u->reservation < oldest)) oldest = u->reservation;
        s->arrivals = 0;
        if (!(room->active & (1u << p))) continue;
        cr_payload *input = &s->inputs[room->tick % INPUTS];
        if (input->size) release(&out->inputs[p], input);
        else out->late |= 1u << p;
    }
    dispatch(room, out, oldest);
    room->history[room->tick % HISTORY] = (closed_tick){.active = room->active};
    room->tick++;
    return true;
}

bool cr_add_report(cr_reports *reports, uint32_t active, uint32_t player, uint64_t hash)
{
    if (player >= CR_PLAYERS) return false;
    const uint32_t bit = 1u << player;
    if (!(active & bit) || (reports->reporters & bit)) return false;
    if (!reports->reporters) reports->hash = hash;
    else if (hash != reports->hash) reports->disputed = true;
    reports->reporters |= bit;
    return true;
}

bool cr_report(cr_relay *room, uint32_t player, uint32_t tick, uint64_t hash)
{
    if (tick >= room->tick || room->tick - tick > HISTORY) return false;
    closed_tick *r = &room->history[tick % HISTORY];
    if (!cr_add_report(&r->reports, r->active, player, hash)) return false;
    if (r->reports.disputed && tick < room->dispute) room->dispute = tick;
    return true;
}

bool cr_get_reports(const cr_relay *room, uint32_t tick, cr_reports *out)
{
    if (tick >= room->tick || room->tick - tick > HISTORY) return false;
    *out = room->history[tick % HISTORY].reports;
    return true;
}

uint32_t cr_dispute(const cr_relay *room) { return room->dispute; }
