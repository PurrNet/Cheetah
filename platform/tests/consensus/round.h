#pragma once

#include <stdbool.h>
#include <stdint.h>

// Logical messages in this experiment, never raw C structs on a wire. Slots and ticks start at zero.
// Arrival times are integer thousandths of a tick. Tick t closes at (t + 1) * CR_STEP, exclusively.
enum { CR_PLAYERS = 4, CR_RATE = 60, CR_STEP = 1000, CR_COMMANDS = 16, CR_BYTES = 64 };
// Exercise the real protocol's separate-command threshold and default datagram chunk size.
// The private fixture admits at most one upload per player at a time.
enum { CR_INLINE_LIMIT = 1024, CR_PART = 1000, CR_LARGE_BYTES = 4096 };

typedef enum cr_kind { CR_JOIN, CR_LEAVE, CR_INPUT, CR_COMMAND, CR_UPLOAD } cr_kind;

typedef struct cr_upload {
    uint32_t number, size, index, length;
    const uint8_t *data; // This part only. Borrowed for the duration of cr_submit.
} cr_upload;

typedef struct cr_attachment {
    uint32_t number, size; // Room-wide download number assigned at dispatch.
    const uint8_t *data;
    uint8_t digest[32];
} cr_attachment;

typedef struct cr_payload {
    uint32_t size;
    uint8_t data[CR_BYTES];
} cr_payload;

typedef struct cr_arrival {
    uint32_t at, player;
    uint32_t connection; // Transport-assigned generation for the slot, starting at zero.
    cr_kind kind;
    uint32_t tick;     // CR_INPUT only
    uint32_t sequence; // CR_COMMAND or CR_UPLOAD, starting at 1
    cr_payload payload;
    cr_upload upload;
} cr_arrival;

typedef struct cr_event {
    cr_kind kind;
    uint32_t player;
} cr_event;

typedef struct cr_command {
    uint32_t player, sequence;
    cr_payload payload;
    cr_attachment attachment; // Instead of payload for a separately transferred command.
} cr_command;

typedef struct cr_frame {
    uint32_t tick, active, late; // Bit per slot in active and late, after membership changes
    uint32_t event_count, command_count;
    cr_event events[2 * CR_PLAYERS];
    cr_payload inputs[CR_PLAYERS]; // Full accepted input, size zero when absent (including late)
    cr_command commands[CR_COMMANDS];
} cr_frame;
