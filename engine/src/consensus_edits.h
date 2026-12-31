// Private to session_consensus.h: what a developer changes of a room's match in an editor (purr_session_room_edit).
//
// An edit goes as commands do, so the order of the closed ticks says when it's in: every machine puts it in the world of
// the tick that has its last part, right after that tick ran. It counts where everyone in the room has said by then that
// their machine is an editor (CONSENSUS_EDITOR), which each says again after every checkpoint: a player who joined from
// one knows nothing of the ticks before it. One that doesn't count is left out by every machine alike, and its sender,
// who sees that too, sends it again.

#ifndef PURR_CONSENSUS_EDITS_H
#define PURR_CONSENSUS_EDITS_H

// The second bytes of these two commands, after CONSENSUS_OPENING: the first says 1 after them, and the second its flags
// and a part of a message. A message is one edit after another, each behind its size
#define CONSENSUS_EDITOR 0xfcu
#define CONSENSUS_EDIT 0xfbu
#define CONSENSUS_EDIT_FIRST 1u
#define CONSENSUS_EDIT_LAST 2u
#define CONSENSUS_EDIT_HEAD 3u
#define CONSENSUS_EDIT_MESSAGE (PURR_ROOM_EDIT_BYTES + 5u)
#define CONSENSUS_EDITS_MOST 1024u   // That wait on this machine
#define CONSENSUS_EDITS_ON_WAY 16u   // Commands of this player's on their way at which edits wait, so the game's have room
#define CONSENSUS_EDIT_PATIENCE 3.0  // Seconds one waits for a room that has a player in no editor

// One of this machine's, until its world has it
typedef struct consensus_edit {
    uint64_t key;
    uint8_t *data;
    uint32_t size;
    uint32_t number; // The command that had its last byte: 0 until that went
    uint32_t in;     // The first tick whose world has it: 0 until it counted
    bool goes;       // It's in the message that's going out
    double asked;
} consensus_edit;

typedef struct consensus_edits {
    // From the closed ticks: the same on every machine
    uint64_t editors; // Who said so since the last checkpoint
    struct {
        uint8_t *data;
        uint32_t size, room;
        bool open; // Every part of it came so far
    } parts[CONSENSUS_PLAYERS];
    purr_writer counted; // The edits of the tick decoded last
    uint64_t told; // As `editors`, but kept across checkpoints: what a developer is told of

    uint32_t said; // In which interval this machine last said it's an editor, from 1
    consensus_edit *mine;
    uint32_t count, room;
    purr_writer going; // The message on its way out...
    uint32_t gone;     // ...and how much of it went
} consensus_edits;

static void consensus_edits_free(consensus_client *room)
{
    consensus_edits *e = room->edits;
    if (!e) return;
    for (uint32_t p = 0; p < CONSENSUS_PLAYERS; p++) free(e->parts[p].data);
    for (uint32_t i = 0; i < e->count; i++) free(e->mine[i].data);
    free(e->mine);
    free(e->counted.data);
    free(e->going.data);
    free(e);
    room->edits = NULL;
}

// What the closed ticks said of them goes, at a checkpoint and as a joining player starts over
static void consensus_forget_edits(consensus_client *room)
{
    consensus_edits *e = room->edits;
    e->editors = 0;
    for (uint32_t p = 0; p < CONSENSUS_PLAYERS; p++) e->parts[p].open = false;
}

// Another player has the seat, or nobody
static void consensus_edits_seat(purr_client *c, uint32_t seat)
{
    consensus_edits *e = c->consensus->edits;
    e->editors &= ~consensus_bit(seat);
    e->told &= ~consensus_bit(seat);
    e->parts[seat].open = false;
    if ((int32_t)seat == c->player) e->said = 0; // One who was silent for a while says it again as soon as they're back
}

static void consensus_edit_remove(consensus_edits *e, uint32_t i)
{
    free(e->mine[i].data);
    e->count--;
    memmove(e->mine + i, e->mine + i + 1u, (e->count - i) * sizeof *e->mine);
}

// This machine's message whose last part was command `number` closed: in the worlds from tick `in` on, or it didn't count
// (0) and goes again, but for what a later one of the same key says anyway
static void consensus_edit_closed(consensus_edits *e, uint32_t number, uint32_t in)
{
    for (uint32_t i = 0; i < e->count; i++) {
        consensus_edit *edit = &e->mine[i];
        if (edit->number != number) continue;
        edit->number = 0;
        edit->in = in;
        bool said_later = false;
        for (uint32_t k = i + 1u; !in && k < e->count; k++) said_later |= e->mine[k].key == edit->key;
        if (said_later) consensus_edit_remove(e, i--);
    }
}

// Whether `data` is one edit after another
static bool consensus_edits_whole(const uint8_t *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    while (!r.failed && r.at < r.size) purr_read_bytes(&r, purr_read_varint(&r));
    return size && !r.failed;
}

// One of the two commands, of player `p`'s as their `number`th, in `tick`
static void consensus_hear_edit(purr_client *c, uint32_t tick, uint32_t p, uint32_t number, const uint8_t *data, uint32_t n)
{
    consensus_client *room = c->consensus;
    consensus_edits *e = room->edits;
    const uint64_t bit = consensus_bit(p);
    if (data[1] == CONSENSUS_EDITOR) {
        e->editors = data[2] ? e->editors | bit : e->editors & ~bit;
        e->told = (e->told & ~bit) | (e->editors & bit);
        return;
    }
    const uint8_t flags = data[2];
    const uint32_t more = n - CONSENSUS_EDIT_HEAD;
    if (flags & CONSENSUS_EDIT_FIRST) {
        e->parts[p].size = 0;
        e->parts[p].open = true;
    }
    // One the build before this one wrote names what that one had (consensus_hear_build)
    if (!(room->rebuilt & bit) || more > CONSENSUS_EDIT_MESSAGE - e->parts[p].size) e->parts[p].open = false;
    if (e->parts[p].open && more) {
        const uint32_t size = e->parts[p].size + more;
        if (size > e->parts[p].room) {
            e->parts[p].room = size + size / 2u;
            e->parts[p].data = realloc(e->parts[p].data, e->parts[p].room);
            if (!e->parts[p].data) purr_out_of_memory();
        }
        memcpy(e->parts[p].data + e->parts[p].size, data + CONSENSUS_EDIT_HEAD, more);
        e->parts[p].size = size;
    }
    if (!(flags & CONSENSUS_EDIT_LAST)) return;
    const bool counts = e->parts[p].open && !(room->active & ~e->editors) &&
                        consensus_edits_whole(e->parts[p].data, e->parts[p].size);
    e->parts[p].open = false;
    if (counts) purr_write_bytes(&e->counted, e->parts[p].data, e->parts[p].size);
    if (e->counted.overflow) purr_out_of_memory();
    if ((int32_t)p == c->player) consensus_edit_closed(e, number, counts ? tick + 1u : 0u);
}

// Whether this machine runs a match somebody changed
static bool consensus_takes_edits(const purr_client *c)
{
    return c->desc.edits && c->desc.edits->apply && c->desc.edits->as != PURR_ROOM_EDITS_REFUSED;
}

// It would come to the room's world only by taking a developer's word for it, which anybody could give in place of one
static bool consensus_edited(purr_client *c)
{
    copy_message(c->message, "A value of this match was changed in an editor's Inspector, which this build of the game doesn't take. "
                 "Join from an editor, or open a new room.", PURR_MESSAGE_BYTES - 1u);
    go_offline(c, PURR_DISCONNECT_FAILED);
    return true;
}

static void hand_over(purr_client *c, purr_event_log *fresh, uint32_t tick, uint8_t as);

// The edits of `f`, onto the world its tick left. `record` as in apply_frame_to: what the match's handlers do of them is
// heard at once and once, as no predicted tick has any
static void consensus_apply_edits(purr_client *c, void *world, const pending_frame *f, bool record)
{
    const purr_room_edits *by = c->desc.edits;
    if (!by || !by->apply) return;
    const bool heard = record && c->game->tick_events && c->desc.events && c->desc.events->taken;
    purr_event_log sent = {0};
    purr_reader r = {f->edits, f->edits_size, 0, false};
    while (r.at < r.size) {
        const uint32_t size = purr_read_varint(&r);
        const uint8_t *data = purr_read_bytes(&r, size);
        if (!data) break;
        (void)by->apply(by->user, world, data, size, heard ? &sent : NULL); // What it refuses, it does on every machine
    }
    if (heard) hand_over(c, &sent, f->tick, PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);
    else purr_event_log_free(&sent);
}

// Commands of this player's that no closed tick had yet, as far as this machine heard
static uint32_t consensus_on_way(const purr_client *c)
{
    return c->consensus->uploaded - c->consensus->received[c->player];
}

// The next message: as many edits as go in one command, or a longer one alone. False with none to send
static bool consensus_edits_gather(consensus_edits *e, uint32_t part)
{
    e->going.grows = true;
    e->going.size = e->gone = 0;
    for (uint32_t i = 0; i < e->count; i++) {
        consensus_edit *edit = &e->mine[i];
        if (edit->in || edit->number) continue;
        if (e->going.size && e->going.size + 5u + edit->size > part) break;
        purr_write_varint(&e->going, edit->size);
        purr_write_bytes(&e->going, edit->data, edit->size);
        edit->goes = true;
        if (e->going.size >= part) break;
    }
    if (e->going.overflow) purr_out_of_memory();
    return e->going.size != 0;
}

// Says that this machine is an editor, and sends what was changed in it
static void consensus_say_edits(purr_client *c)
{
    consensus_client *room = c->consensus;
    consensus_edits *e = room->edits;
    for (uint32_t i = 0; i < e->count; i++) {
        if (e->mine[i].in && c->verified >= e->mine[i].in) consensus_edit_remove(e, i--);
    }
    if (!consensus_takes_edits(c) || c->desc.edits->as != PURR_ROOM_EDITS_MADE || room->agreed) return;
    const uint32_t now = c->heard_tick / CONSENSUS_CHECKPOINT_INTERVAL + 1u;
    if (e->said != now && consensus_on_way(c) < CONSENSUS_EDITS_ON_WAY) {
        const uint8_t said[3] = {CONSENSUS_OPENING, CONSENSUS_EDITOR, 1u};
        consensus_send(c, 0x11, ++room->uploaded, said, sizeof said);
        e->said = now;
    }
    const uint32_t part = consensus_inline(c) - CONSENSUS_EDIT_HEAD;
    while (e->count && consensus_on_way(c) < CONSENSUS_EDITS_ON_WAY) {
        if (!e->going.size) {
            if (room->active & ~e->editors) break; // It wouldn't count
            if (!consensus_edits_gather(e, part)) break;
        }
        const uint32_t left = e->going.size - e->gone, n = left < part ? left : part;
        uint8_t said[CONSENSUS_INLINE] = {CONSENSUS_OPENING, CONSENSUS_EDIT};
        said[2] = (uint8_t)((e->gone ? 0u : CONSENSUS_EDIT_FIRST) | (n == left ? CONSENSUS_EDIT_LAST : 0u));
        memcpy(said + CONSENSUS_EDIT_HEAD, e->going.data + e->gone, n);
        consensus_send(c, 0x11, ++room->uploaded, said, CONSENSUS_EDIT_HEAD + n);
        e->gone += n;
        if (n < left) continue;
        for (uint32_t i = 0; i < e->count; i++) {
            if (!e->mine[i].goes) continue;
            e->mine[i].goes = false;
            e->mine[i].number = room->uploaded;
        }
        e->going.size = 0;
    }
    // With somebody here who is in no editor none counts any more: the developer sees the match's own value again
    if (!(room->active & ~e->told)) return;
    for (uint32_t i = 0; i < e->count; i++) {
        const consensus_edit *edit = &e->mine[i];
        if (!edit->in && !edit->number && !edit->goes && c->now - edit->asked > CONSENSUS_EDIT_PATIENCE) consensus_edit_remove(e, i--);
    }
}

// The build that wrote them went: its names may be none of the next one's
static void consensus_edits_rebuilt(consensus_client *room)
{
    consensus_edits *e = room->edits;
    while (e->count) consensus_edit_remove(e, e->count - 1u);
    e->going.size = e->gone = 0;
    for (uint32_t p = 0; p < CONSENSUS_PLAYERS; p++) e->parts[p].open = false;
}

static bool consensus_edit_add(purr_client *c, uint64_t key, const uint8_t *data, uint32_t size)
{
    consensus_edits *e = c->consensus->edits;
    consensus_edit *edit = NULL;
    for (uint32_t i = 0; i < e->count && !edit; i++) {
        consensus_edit *each = &e->mine[i];
        if (each->key == key && !each->in && !each->number && !each->goes) edit = each;
    }
    if (!edit) {
        if (e->count == CONSENSUS_EDITS_MOST) return false;
        if (e->count == e->room) {
            e->room = e->room ? 2u * e->room : 8u;
            e->mine = realloc(e->mine, e->room * sizeof *e->mine);
            if (!e->mine) purr_out_of_memory();
        }
        edit = &e->mine[e->count++];
        *edit = (consensus_edit){.key = key};
    }
    free(edit->data);
    edit->data = purr_alloc(size);
    memcpy(edit->data, data, size);
    edit->size = size;
    edit->asked = c->now;
    return true;
}

#endif
