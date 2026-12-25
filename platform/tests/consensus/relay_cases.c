#include "relay.h"
#include "purr/sha256.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "relay case failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    return false; \
} } while (0)

static bool membership_on(cr_relay *room, uint32_t at, uint32_t p, cr_kind kind, uint32_t connection)
{
    return cr_submit(room, &(cr_arrival){.at = at, .player = p, .kind = kind, .connection = connection});
}

static bool membership(cr_relay *room, uint32_t at, uint32_t p, cr_kind kind)
{
    return membership_on(room, at, p, kind, 0);
}

static bool input(cr_relay *room, uint32_t at, uint32_t p, uint32_t tick, uint8_t byte)
{
    return cr_submit(room, &(cr_arrival){.at = at, .player = p, .kind = CR_INPUT,
                                         .tick = tick, .payload = {1, {byte}}});
}

static bool command(cr_relay *room, uint32_t at, uint32_t p, uint32_t seq, uint8_t byte)
{
    return cr_submit(room, &(cr_arrival){.at = at, .player = p, .kind = CR_COMMAND,
                                         .sequence = seq, .payload = {1, {byte}}});
}

static cr_arrival piece(uint32_t at, uint32_t player, uint32_t sequence, uint32_t number,
                        const uint8_t *bytes, uint32_t size, uint32_t index)
{
    const uint32_t offset = index * CR_PART, left = size - offset;
    return (cr_arrival){.kind = CR_UPLOAD, .at = at, .player = player, .sequence = sequence,
                        .upload = {number, size, index, left < CR_PART ? left : CR_PART, bytes + offset}};
}

static bool uploads(cr_relay *room)
{
    cr_frame f;
    uint8_t source[CR_LARGE_BYTES], digest[32];
    for (uint32_t i = 0; i < sizeof source; i++) source[i] = (uint8_t)(i * 13u + i / CR_PART);
    purr_sha256_of(source, sizeof source, digest);
    const cr_arrival first = piece(0, 0, 1, 1, source, sizeof source, 0);
    CHECK(!cr_submit(room, &first));
    CHECK(membership(room, 0, 0, CR_JOIN) && membership(room, 0, 1, CR_JOIN));
    cr_arrival bad = first;
    bad.upload.number = 0;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.sequence = 0;
    CHECK(!cr_submit(room, &bad));
    bad.sequence = 33;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.upload.size = CR_INLINE_LIMIT;
    CHECK(!cr_submit(room, &bad));
    bad.upload.size = CR_LARGE_BYTES + 1;
    CHECK(!cr_submit(room, &bad));
    bad.upload.size = UINT32_MAX;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.upload.index = UINT32_MAX;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.upload.data = NULL;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.payload.size = 1;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.upload.length--;
    CHECK(!cr_submit(room, &bad));
    const uint32_t tail = (CR_LARGE_BYTES - 1u) / CR_PART;
    bad = piece(0, 0, 1, 1, source, sizeof source, tail);
    bad.upload.length++;
    CHECK(!cr_submit(room, &bad) && !cr_upload_bytes(room));

    // Out of order, with a forged duplicate and a missing part. The relay owns its copy.
    for (uint32_t i = tail; i > 0; i--) {
        const cr_arrival a = piece(0, 0, 1, 1, source, sizeof source, i);
        CHECK(cr_submit(room, &a) && !cr_submit(room, &a));
        source[i * CR_PART] ^= 1u;
        CHECK(!cr_submit(room, &a));
    }
    bad = first;
    bad.upload.size--;
    CHECK(!cr_submit(room, &bad));
    bad = first;
    bad.sequence++;
    CHECK(!cr_submit(room, &bad));
    bad.upload.number++;
    CHECK(!cr_submit(room, &bad));
    CHECK(!command(room, 0, 0, 1, 99) && command(room, 0, 0, 2, 2));
    CHECK(command(room, 0, 1, 1, 5));
    CHECK(cr_upload_bytes(room) == sizeof source);
    CHECK(cr_close(room, CR_STEP, &f) && f.command_count == 1 && f.commands[0].player == 1);
    cr_arrival retry = first;
    retry.at = CR_STEP;
    CHECK(cr_submit(room, &retry));
    memset(source, 0, sizeof source);
    CHECK(cr_close(room, 2 * CR_STEP, &f) && !f.command_count);
    CHECK(!f.commands[0].attachment.data); // A reservation exposes no bytes.
    CHECK(cr_close(room, 3 * CR_STEP, &f) && f.command_count == 2);
    const cr_attachment *attachment = &f.commands[0].attachment;
    CHECK(!f.commands[0].player && f.commands[0].sequence == 1 && !f.commands[0].payload.size);
    CHECK(attachment->number == 1 && attachment->size == CR_LARGE_BYTES && attachment->data);
    CHECK(!memcmp(attachment->digest, digest, sizeof digest));
    purr_sha256_of(attachment->data, attachment->size, digest);
    CHECK(!memcmp(attachment->digest, digest, sizeof digest));
    CHECK(f.commands[1].sequence == 2 && f.commands[1].payload.data[0] == 2);
    retry.at = 3 * CR_STEP;
    CHECK(!cr_submit(room, &retry)); // Already dispatched.
    retry.sequence = 3;
    CHECK(!cr_submit(room, &retry)); // An old generation cannot begin a new command.
    retry.upload.number = 2;
    CHECK(cr_submit(room, &retry) && cr_upload_bytes(room) == 2 * sizeof source);
    CHECK(membership(room, retry.at, 0, CR_LEAVE) && cr_upload_bytes(room) == sizeof source);
    CHECK(!cr_close(room, retry.at, &f) && attachment->data[1] == 13);
    CHECK(cr_close(room, 4 * CR_STEP, &f) && !cr_upload_bytes(room) && !f.command_count);
    return true;
}

static bool upload_order(cr_relay *room)
{
    // A full round of uploads completes backwards. Each waits behind four inline commands.
    // A whole multiple of the part length has no empty trailing part.
    uint8_t bytes[2 * CR_PART] = {0};
    for (uint32_t i = CR_PLAYERS; i > 0; i--) {
        const uint32_t p = i - 1u;
        CHECK(membership(room, 0, p, CR_JOIN));
        bytes[0] = (uint8_t)i;
        for (uint32_t index = 0; index < 2; index++) {
            const cr_arrival part = piece(0, p, 5, 1, bytes, sizeof bytes, index);
            CHECK(cr_submit(room, &part));
        }
        for (uint32_t seq = 1; seq <= 4; seq++) CHECK(command(room, 0, p, seq, 1));
        const cr_arrival other = piece(0, p, 6, 2, bytes, sizeof bytes, 0);
        CHECK(!cr_submit(room, &other));
    }
    cr_frame f;
    CHECK(cr_close(room, CR_STEP, &f) && f.command_count == CR_COMMANDS);
    for (uint32_t i = 0; i < CR_COMMANDS; i++) CHECK(!f.commands[i].attachment.size);
    CHECK(cr_close(room, 2 * CR_STEP, &f) && !f.command_count);
    CHECK(cr_upload_bytes(room) == CR_PLAYERS * sizeof bytes);
    for (uint32_t i = 0; i < CR_PLAYERS; i++) {
        CHECK(cr_close(room, (i + 3u) * CR_STEP, &f) && f.command_count == 1);
        const cr_command *cmd = &f.commands[0];
        CHECK(cmd->player == i && cmd->sequence == 5 && cmd->attachment.number == i + 1u);
        CHECK(cmd->attachment.size == sizeof bytes && cmd->attachment.data[0] == i + 1u);
        CHECK(cr_upload_bytes(room) == (CR_PLAYERS - i) * sizeof bytes);
    }
    return true;
}

static bool upload_pressure(cr_relay *room)
{
    // Slot 3 keeps the inline cursor at zero. Fresh uploads from slots 0 and 1
    // must not jump ahead of the waiting slot 2, even if they are visited first.
    uint8_t bytes[CR_INLINE_LIMIT + 1] = {0};
    for (uint32_t p = 0; p < CR_PLAYERS; p++) CHECK(membership(room, 0, p, CR_JOIN));
    uint32_t sequence[3] = {0};
    for (uint32_t t = 0; t <= 12; t++) {
        const uint32_t at = t * CR_STEP;
        for (uint32_t p = 0; p < 3; p++) {
            if (t && (t < 2 || p != (t - 2u) % 3u)) continue;
            const uint32_t n = ++sequence[p];
            for (uint32_t i = 0; i < 2; i++) {
                cr_arrival a = piece(at, p, n, n, bytes, sizeof bytes, i);
                CHECK(cr_submit(room, &a));
            }
        }
        CHECK(command(room, at, 3, t + 1u, 5));
        cr_frame f;
        CHECK(cr_close(room, at + CR_STEP, &f) && f.command_count == (t ? 2u : 1u));
        if (t) {
            CHECK(f.commands[0].player == (t - 1u) % 3u && f.commands[0].attachment.number == t);
            CHECK(f.commands[0].sequence == (t - 1u) / 3u + 1u);
        }
        CHECK(f.commands[f.command_count - 1u].player == 3);
    }
    return true;
}

static bool upload_expiry(cr_relay *room)
{
    uint8_t bytes[CR_INLINE_LIMIT + 1] = {0};
    cr_arrival head = piece(0, 0, 2, 1, bytes, sizeof bytes, 0);
    cr_arrival tail = piece(0, 0, 2, 1, bytes, sizeof bytes, 1);
    CHECK(membership(room, 0, 0, CR_JOIN));
    CHECK(cr_submit(room, &head));
    for (uint32_t i = 1; i < 200; i++) CHECK(!cr_submit(room, &head));
    CHECK(!cr_submit(room, &tail)); // Repeated parts use the same budget as other messages.
    cr_frame f;
    const uint32_t expires = CR_RATE * 4 * CR_STEP;
    for (uint32_t now = CR_STEP; now <= expires; now += CR_STEP) {
        CHECK(cr_close(room, now, &f) && !f.command_count);
        CHECK(cr_upload_bytes(room) == (now == expires ? 0u : sizeof bytes));
    }
    head.at = tail.at = expires;
    CHECK(!cr_submit(room, &tail));
    head.upload.number = tail.upload.number = 2;
    CHECK(cr_submit(room, &tail) && cr_submit(room, &head));
    CHECK(membership(room, expires, 0, CR_LEAVE) && !cr_upload_bytes(room));
    CHECK(membership_on(room, expires, 0, CR_JOIN, 1));
    CHECK(!cr_submit(room, &tail)); // Complete but queued bytes were dropped on leave.
    CHECK(cr_submit(room, &(cr_arrival){.at = expires, .connection = 1, .kind = CR_COMMAND,
                                        .sequence = 1, .payload = {1, {1}}}));
    cr_arrival alias = piece(expires, 0, 1, 3, bytes, sizeof bytes, 0);
    alias.connection = 1;
    CHECK(!cr_submit(room, &alias));
    head.connection = tail.connection = 1;
    head.upload.number = tail.upload.number = 1;
    CHECK(cr_submit(room, &tail) && cr_submit(room, &head));
    CHECK(cr_close(room, expires + CR_STEP, &f) && f.command_count == 1);
    CHECK(!f.commands[0].attachment.data);
    head.at = tail.at = expires + CR_STEP;
    CHECK(membership_on(room, head.at, 0, CR_LEAVE, 1) && membership_on(room, head.at, 0, CR_JOIN, 2));
    CHECK(!cr_submit(room, &tail));
    cr_arrival stale = head;
    bytes[0] = 9;
    head.connection = tail.connection = 2;
    CHECK(cr_submit(room, &tail) && !cr_submit(room, &stale) && cr_submit(room, &head));
    CHECK(cr_upload_bytes(room) == sizeof bytes); // Leaving freed the undisclosed reservation.
    CHECK(cr_close(room, expires + 2 * CR_STEP, &f) && !f.command_count);
    CHECK(cr_close(room, expires + 3 * CR_STEP, &f) && f.command_count == 1);
    CHECK(f.commands[0].attachment.number == 1 && f.commands[0].attachment.size == sizeof bytes);
    CHECK(f.commands[0].sequence == 2 && f.commands[0].attachment.data[0] == 9);
    return true;
}

static bool deadlines(cr_relay *room)
{
    cr_frame f;
    memset(&f, 0xA5, sizeof f);
    uint8_t untouched[sizeof f];
    memcpy(untouched, &f, sizeof f);
    CHECK(!membership(room, 0, UINT32_MAX, CR_JOIN));
    CHECK(!input(room, 0, 0, 0, 1));
    CHECK(membership(room, 0, 0, CR_JOIN));
    CHECK(!membership(room, 0, 0, CR_JOIN));
    CHECK(!cr_submit(room, &(cr_arrival){.kind = CR_INPUT}));
    CHECK(!cr_submit(room, &(cr_arrival){.kind = CR_INPUT, .payload.size = CR_BYTES + 1}));
    CHECK(!cr_submit(room, &(cr_arrival){.kind = CR_COMMAND, .sequence = 1, .payload.size = UINT32_MAX}));
    CHECK(cr_submit(room, &(cr_arrival){.kind = CR_INPUT, .payload = {CR_BYTES, {1, 2}}}));
    CHECK(input(room, 1, 0, CR_RATE + 7, 42)); // Last legal future slot.
    CHECK(!input(room, 1, 0, CR_RATE + 8, 88)); // Would alias tick zero.
    CHECK(!input(room, 1, 0, UINT32_MAX, 0));
    CHECK(input(room, CR_STEP - 1, 0, 0, 3));
    CHECK(!input(room, 1, 0, 0, 4));
    CHECK(!input(room, CR_STEP, 0, 0, 5));
    CHECK(!cr_close(room, CR_STEP - 1, &f));
    CHECK(!memcmp(&f, untouched, sizeof f));
    CHECK(cr_close(room, CR_STEP, &f));
    CHECK(f.tick == 0 && f.inputs[0].size == 1 && f.inputs[0].data[0] == 3 && !f.inputs[0].data[1]);
    CHECK(!cr_close(room, CR_STEP, &f));
    CHECK(!input(room, CR_STEP, 0, 0, 6));
    CHECK(input(room, CR_STEP, 0, CR_RATE + 8, 43)); // Reuse the released slot.
    const uint32_t now = (CR_RATE + 10) * CR_STEP;
    for (uint32_t t = 1; t < CR_RATE + 10; t++) {
        CHECK(cr_close(room, now, &f) && f.tick == t);
        if (t == CR_RATE + 7) CHECK(!f.late && f.inputs[0].data[0] == 42);
        else if (t == CR_RATE + 8) CHECK(!f.late && f.inputs[0].data[0] == 43);
        else CHECK(f.late == 1 && !f.inputs[0].size);
    }
    CHECK(!cr_close(room, now, &f));
    return true;
}

static bool ordering(cr_relay *room)
{
    cr_frame f;
    for (uint32_t p = 0; p < 3; p++) CHECK(membership(room, 0, p, CR_JOIN));
    CHECK(!command(room, 0, 0, 0, 0) && !command(room, 0, 0, 33, 0));
    CHECK(command(room, 0, 0, 32, 32) && command(room, 0, 0, 2, 2));
    CHECK(!command(room, 0, 0, 2, 255));
    CHECK(command(room, 0, 1, 1, 1));
    CHECK(cr_close(room, CR_STEP, &f) && f.command_count == 1 && f.commands[0].player == 1);
    CHECK(!command(room, CR_STEP, 1, 1, 255));
    // Each sends six consecutive commands in reverse order. A gap blocked slot 0's earlier
    // command, but its original bytes must survive both the gap and a conflicting copy.
    for (uint32_t p = 0; p < 3; p++) {
        for (uint32_t i = 6; i; i--) {
            const uint32_t seq = i + (p == 1);
            if (p || seq != 2) CHECK(command(room, CR_STEP, p, seq, (uint8_t)seq));
        }
    }
    CHECK(cr_close(room, 2 * CR_STEP, &f) && f.command_count == CR_COMMANDS);
    for (uint32_t i = 0; i < 18; i++) {
        if (i == CR_COMMANDS) CHECK(cr_close(room, 3 * CR_STEP, &f) && f.command_count == 18 - CR_COMMANDS);
        const cr_command *cmd = &f.commands[i % CR_COMMANDS];
        const uint32_t p = (i + 2u) % 3u; // First after the last dispatch, skipping absent slot 3.
        CHECK(cmd->player == p && cmd->sequence == 1 + i / 3 + (p == 1));
        CHECK(cmd->payload.size == 1 && cmd->payload.data[0] == cmd->sequence);
    }
    CHECK(command(room, 3 * CR_STEP, 0, 33, 33)); // Wrap the sequence ring.
    for (uint32_t i = 7; i <= 31; i++) CHECK(command(room, 3 * CR_STEP, 0, i, (uint8_t)i));
    CHECK(cr_close(room, 4 * CR_STEP, &f) && f.command_count == CR_COMMANDS);
    CHECK(cr_close(room, 5 * CR_STEP, &f) && f.command_count == 11);
    CHECK(f.commands[9].payload.data[0] == 32 && f.commands[10].payload.data[0] == 33);
    return true;
}

static bool churn(cr_relay *room)
{
    cr_frame f;
    CHECK(membership(room, 0, 0, CR_JOIN) && membership(room, 0, 1, CR_JOIN));
    CHECK(command(room, 0, 0, 1, 42) && input(room, 0, 0, 1, 42));
    CHECK(cr_close(room, CR_STEP, &f) && f.command_count == 1);
    CHECK(command(room, CR_STEP, 0, 2, 43));
    CHECK(membership(room, CR_STEP, 0, CR_LEAVE));
    CHECK(!membership(room, CR_STEP, 0, CR_LEAVE) && !command(room, CR_STEP, 0, 2, 99));
    CHECK(membership_on(room, CR_STEP, 0, CR_JOIN, 1));
    CHECK(membership(room, CR_STEP, 1, CR_LEAVE));
    CHECK(membership_on(room, CR_STEP, 0, CR_LEAVE, 1)); // Cancels the join across slot 1's leave.
    CHECK(membership_on(room, CR_STEP, 0, CR_JOIN, 2));
    CHECK(!membership_on(room, CR_STEP, 0, CR_LEAVE, 1));
    CHECK(!command(room, CR_STEP, 0, 2, 99) && !input(room, CR_STEP, 0, 1, 99));
    cr_arrival next = {.at = CR_STEP, .connection = 2, .kind = CR_COMMAND, .sequence = 1, .payload = {1, {44}}};
    CHECK(!cr_submit(room, &next));
    next.sequence = 2;
    CHECK(cr_submit(room, &next));
    CHECK(cr_close(room, 2 * CR_STEP, &f) && f.active == 1 && f.late == 1 && f.event_count == 3);
    CHECK(f.events[0].kind == CR_LEAVE && f.events[0].player == 0);
    CHECK(f.events[1].kind == CR_LEAVE && f.events[1].player == 1);
    CHECK(f.events[2].kind == CR_JOIN && f.events[2].player == 0);
    CHECK(f.command_count == 1 && f.commands[0].sequence == 2 && f.commands[0].payload.data[0] == 44);

    // At full capacity every slot can still leave and return between deadlines.
    uint32_t generation[CR_PLAYERS] = {2, 1};
    for (uint32_t p = 1; p < CR_PLAYERS; p++)
        CHECK(membership_on(room, 2 * CR_STEP, p, CR_JOIN, generation[p]));
    CHECK(cr_close(room, 3 * CR_STEP, &f));
    for (uint32_t i = 0; i < CR_PLAYERS * 2; i++) {
        const uint32_t p = i % CR_PLAYERS;
        CHECK(membership_on(room, 3 * CR_STEP, p, CR_LEAVE, generation[p]));
        generation[p]++;
        CHECK(membership_on(room, 3 * CR_STEP, p, CR_JOIN, generation[p]));
    }
    CHECK(cr_close(room, 4 * CR_STEP, &f) && f.event_count == 2 * CR_PLAYERS);
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        CHECK(f.events[p].kind == CR_LEAVE && f.events[p].player == p);
        CHECK(f.events[p + CR_PLAYERS].kind == CR_JOIN && f.events[p + CR_PLAYERS].player == p);
    }
    return true;
}

static bool independent(cr_relay *room)
{
    // Neither a false duplicate nor a matching majority can reverse a disagreement.
    cr_reports reports = {0};
    CHECK(cr_add_report(&reports, 7, 0, 0) && !cr_add_report(&reports, 7, 0, 8));
    CHECK(!reports.disputed && cr_add_report(&reports, 7, 1, 8) && reports.disputed);
    CHECK(cr_add_report(&reports, 7, 2, 0) && reports.disputed && reports.reporters == 7);
    cr_frame f;
    CHECK(membership(room, 0, 0, CR_JOIN) && membership(room, 0, 1, CR_JOIN));
    for (uint32_t i = 0; i < 200; i++) CHECK(input(room, 0, 0, 0, (uint8_t)i));
    CHECK(!input(room, 0, 0, 0, 200) && input(room, 0, 1, 0, 1));
    CHECK(!cr_report(room, 1, 0, 0));
    CHECK(!cr_get_reports(room, 0, &reports));
    CHECK(cr_close(room, CR_STEP, &f) && f.inputs[0].data[0] == 199);
    CHECK(input(room, CR_STEP, 0, 1, 9));
    CHECK(cr_close(room, 2 * CR_STEP, &f));
    CHECK(!cr_report(room, UINT32_MAX, 1, 0) && !cr_report(room, 2, 1, 0));
    CHECK(cr_report(room, 0, 1, 0) && !cr_report(room, 0, 1, 1));
    CHECK(cr_dispute(room) == UINT32_MAX);
    CHECK(cr_report(room, 1, 1, 1) && cr_dispute(room) == 1);
    CHECK(membership(room, 2 * CR_STEP, 1, CR_LEAVE));
    const uint32_t history = CR_RATE * 4;
    for (uint32_t i = 3; i <= history; i++) CHECK(cr_close(room, i * CR_STEP, &f));
    CHECK(!cr_report(room, 1, 2, 9)); // Slot 1 may only attest to earlier ticks.
    CHECK(cr_report(room, 1, 0, 7) && cr_report(room, 0, 0, 8) && cr_dispute(room) == 0);
    CHECK(cr_get_reports(room, 0, &reports) && reports.disputed && reports.reporters == 3);
    CHECK(cr_close(room, (history + 1) * CR_STEP, &f));
    CHECK(!cr_get_reports(room, 0, &reports));
    CHECK(!cr_report(room, 0, 0, 0) && cr_report(room, 0, history, 0));
    CHECK(cr_dispute(room) == 0);
    return true;
}

bool cr_relay_cases(void)
{
    bool (*const cases[])(cr_relay *) = {deadlines, ordering, churn, independent, uploads, upload_order,
                                         upload_pressure, upload_expiry};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        cr_relay *room = cr_create();
        CHECK(room);
        const bool ok = cases[i](room);
        cr_destroy(room);
        if (!ok) return false;
    }
    return true;
}
