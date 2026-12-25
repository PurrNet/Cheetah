#pragma once

#include "game.h"
#include "round.h"

bool cr_start(purr_world *world, uint32_t seed);
// Both consumers of settled frames accept exactly the same game payloads.
bool cr_input(const cr_payload *value, purr_input *input);
bool cr_command_valid(const cr_command *cmd);
static inline uint32_t cr_size(const cr_command *cmd)
{
    return cmd->attachment.size ? cmd->attachment.size : cmd->payload.size;
}
static inline const uint8_t *cr_data(const cr_command *cmd)
{
    return cmd->attachment.size ? cmd->attachment.data : cmd->payload.data;
}
// A rejected frame invalidates the candidate world. Discard it without publishing it.
bool cr_apply(purr_world *world, const cr_frame *frame, const purr_jobs *jobs, uint64_t *hash);
// Live settled-only consumer. Historical replay always uses cr_apply without a sink.
bool cr_apply_events(purr_world *world, const cr_frame *frame, const purr_jobs *jobs, uint64_t *hash,
                     purr_event_log *events);
