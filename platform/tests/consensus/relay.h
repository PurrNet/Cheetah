#pragma once

#include <stddef.h>
#include "round.h"

// One sequencer per room. Only the transport supplies arrival time, player slot and membership
// events. Pending input samples stay private. Players cannot set the clock or request a close.
typedef struct cr_relay cr_relay;

cr_relay *cr_create(void);
void cr_destroy(cr_relay *room);
size_t cr_room_bytes(void);
// Additional heap bytes for incoming uploads and the last closed tick's attachments.
size_t cr_upload_bytes(const cr_relay *room);

// Process arrivals in timestamp order. First close any ticks due at or before that timestamp.
// False for invalid or stale data, repeated parts and commands already queued or applied.
// The transport advances the slot's connection generation on leave. Upload numbering
// restarts on reconnect, command sequences continue. A partial upload expires after
// four seconds. Retry the same command sequence under a fresh upload number.
bool cr_submit(cr_relay *room, const cr_arrival *arrival);
// Releases one due frame. False leaves out untouched. Call again to drain all due ticks.
// One dispatch per tick from the private queue. Download number and bytes appear together.
// Attachment bytes belong to the relay until its next successful close or destruction.
bool cr_close(cr_relay *room, uint32_t now, cr_frame *out);

// The same comparison for live ticks and the history retained for late joiners. Only the
// first report from each player present at that tick counts. Disagreement is sticky.
typedef struct cr_reports {
    uint64_t hash;
    uint32_t reporters;
    bool disputed;
} cr_reports;

bool cr_add_report(cr_reports *reports, uint32_t active, uint32_t player, uint64_t hash);
// A mismatch is accepted and remembered. No report ever blocks the simulation clock.
bool cr_report(cr_relay *room, uint32_t player, uint32_t tick, uint64_t hash);
bool cr_get_reports(const cr_relay *room, uint32_t tick, cr_reports *out);
uint32_t cr_dispute(const cr_relay *room); // Earliest conflicting tick, or UINT32_MAX.

bool cr_relay_cases(void);
