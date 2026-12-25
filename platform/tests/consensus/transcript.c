#include "transcript.h"
#include "purr/sha256.h"

#include <string.h>

static void put(purr_writer *w, const cr_payload *p)
{
    if (!p->size || p->size > CR_BYTES) {
        w->overflow = true;
        return;
    }
    purr_write_u8(w, (uint8_t)p->size);
    purr_write_bytes(w, p->data, p->size);
}

bool cr_intact(const cr_attachment *a)
{
    if (!a->data || !a->number || a->size <= CR_INLINE_LIMIT || a->size > CR_LARGE_BYTES) return false;
    uint8_t digest[32];
    purr_sha256_of(a->data, a->size, digest);
    return !memcmp(digest, a->digest, sizeof digest);
}

static bool encode(purr_writer *w, const cr_frame *f, bool archive)
{
    if (f->event_count > 2 * CR_PLAYERS || f->command_count > CR_COMMANDS) return false;
    purr_write_varint(w, f->tick);
    purr_write_u8(w, (uint8_t)f->event_count);
    for (uint32_t i = 0; i < f->event_count; i++) {
        purr_write_u8(w, (uint8_t)f->events[i].kind);
        purr_write_u8(w, (uint8_t)f->events[i].player);
    }
    purr_write_u8(w, (uint8_t)f->late);
    for (uint32_t p = 0; p < CR_PLAYERS; p++)
        if ((f->active & ~f->late) & (1u << p)) put(w, &f->inputs[p]);
    purr_write_u8(w, (uint8_t)f->command_count);
    bool attached = false;
    for (uint32_t i = 0; i < f->command_count; i++) {
        const cr_command *cmd = &f->commands[i];
        if (cmd->player >= CR_PLAYERS) return false;
        purr_write_u8(w, (uint8_t)cmd->player);
        purr_write_varint(w, cmd->sequence);
        const cr_attachment *a = &cmd->attachment;
        if (!a->size) {
            put(w, &cmd->payload);
            continue;
        }
        if (attached || cmd->payload.size || !a->number ||
            a->size <= CR_INLINE_LIMIT || a->size > CR_LARGE_BYTES || !a->data) return false;
        attached = true;
        purr_write_u8(w, 0); // A zero length cannot name an inline command.
        purr_write_varint(w, a->number);
        purr_write_varint(w, a->size);
        purr_write_bytes(w, a->digest, sizeof a->digest);
        if (archive) purr_write_bytes(w, a->data, a->size);
    }
    return !w->overflow;
}

static bool get(purr_reader *r, cr_payload *p, uint32_t size)
{
    p->size = size;
    if (!p->size || p->size > CR_BYTES) return false;
    const uint8_t *bytes = purr_read_bytes(r, p->size);
    if (!bytes) return false;
    memcpy(p->data, bytes, p->size);
    return true;
}

static bool decode(purr_reader *in, cr_cursor *cursor, cr_frame *frame, bool archive)
{
    purr_reader r = *in;
    cr_cursor c = *cursor;
    cr_frame f = {.tick = purr_read_varint(&r)};
    if (f.tick != c.next++) return false;
    f.event_count = purr_read_u8(&r);
    if (f.event_count > 2 * CR_PLAYERS) return false;
    for (uint32_t i = 0; i < f.event_count; i++) {
        cr_event *e = &f.events[i];
        e->kind = (cr_kind)purr_read_u8(&r);
        e->player = purr_read_u8(&r);
        if (e->player >= CR_PLAYERS || (e->kind != CR_JOIN && e->kind != CR_LEAVE)) return false;
        const uint32_t bit = 1u << e->player;
        if (((c.active & bit) != 0) == (e->kind == CR_JOIN)) return false;
        c.active ^= bit;
    }
    f.active = c.active;
    f.late = purr_read_u8(&r);
    if (f.late & ~f.active) return false;
    for (uint32_t p = 0; p < CR_PLAYERS; p++)
        if (((f.active & ~f.late) & (1u << p)) && !get(&r, &f.inputs[p], purr_read_u8(&r))) return false;
    f.command_count = purr_read_u8(&r);
    if (f.command_count > CR_COMMANDS) return false;
    bool attached = false;
    for (uint32_t i = 0; i < f.command_count; i++) {
        cr_command *cmd = &f.commands[i];
        cmd->player = purr_read_u8(&r);
        cmd->sequence = purr_read_varint(&r);
        if (cmd->player >= CR_PLAYERS || !(f.active & (1u << cmd->player)) || !cmd->sequence ||
            cmd->sequence != ++c.sequence[cmd->player]) return false;
        const uint32_t size = purr_read_u8(&r);
        if (size) {
            if (!get(&r, &cmd->payload, size)) return false;
            continue;
        }
        cr_attachment *a = &cmd->attachment;
        a->number = purr_read_varint(&r);
        a->size = purr_read_varint(&r);
        const uint8_t *digest = purr_read_bytes(&r, sizeof a->digest);
        if (!digest || attached || !a->number || a->number != c.download + 1u ||
            a->size <= CR_INLINE_LIMIT || a->size > CR_LARGE_BYTES) return false;
        attached = true;
        c.download = a->number;
        memcpy(a->digest, digest, sizeof a->digest);
        if (archive) {
            a->data = purr_read_bytes(&r, a->size);
            if (!cr_intact(a)) return false;
        }
    }
    if (r.failed) return false;
    *in = r;
    *cursor = c;
    *frame = f;
    return true;
}

bool cr_append(purr_writer *w, const cr_frame *f) { return encode(w, f, true); }
bool cr_write_live(purr_writer *w, const cr_frame *f) { return encode(w, f, false); }
bool cr_read(purr_reader *r, cr_cursor *c, cr_frame *f) { return decode(r, c, f, true); }
bool cr_read_live(purr_reader *r, cr_cursor *c, cr_frame *f) { return decode(r, c, f, false); }
