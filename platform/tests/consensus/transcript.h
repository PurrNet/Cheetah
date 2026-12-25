#pragma once

#include "round.h"
#include "purr/net.h"

// Private fixture encoding. No game code or world hashes are needed to retain a closed tick.
// Five bytes per varint, one byte per count, mask, slot, kind and payload length.
// An attachment's number, length and SHA-256 fit within the inline payload allowance.
enum { CR_FRAME_BYTES = 5 + 3 + 4 * CR_PLAYERS + (1 + CR_BYTES) * CR_PLAYERS
                        + (1 + 5 + 1 + CR_BYTES) * CR_COMMANDS,
       CR_RECORD_BYTES = CR_FRAME_BYTES + CR_LARGE_BYTES };

typedef struct cr_cursor {
    uint32_t next, active, sequence[CR_PLAYERS], download;
} cr_cursor;

// Recovery and replay retain complete records. Read attachments borrow the reader's storage.
bool cr_append(purr_writer *out, const cr_frame *frame);
bool cr_read(purr_reader *in, cr_cursor *cursor, cr_frame *frame);
// Live frames carry only references. Resolve and check each attachment before using the frame.
bool cr_write_live(purr_writer *out, const cr_frame *frame);
bool cr_read_live(purr_reader *in, cr_cursor *cursor, cr_frame *frame);
bool cr_intact(const cr_attachment *attachment);
