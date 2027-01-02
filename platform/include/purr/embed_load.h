#pragma once

// The host purr builds for another program (purr_embed beside the game's libraries, `purr unity -o <folder>`): loading it
// and finding every function of purr/embed.h in it, for native hosts (Godot's extension, unreal/native). A program with
// the host linked into it (iOS) fills the same table with PURR_EMBED_LINKED.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/embed.h"

// Each of purr/embed.h's functions, purr_embed_<name>, in its order
// <embed_api list>
#define PURR_EMBED_API(X) \
    X(abi) X(create) X(destroy) X(frame) X(frame_first) X(frame_begin) X(frame_ready) X(player_camera) X(status_of) \
    X(view) X(view_want) X(view_again) X(hear_again) X(hears_verified) X(view_more) X(inspect) X(late_views) \
    X(view_pass) X(view_passes) X(view_verified) X(schema) X(log_next) X(problems) X(built_by) X(reload_check) \
    X(edits_next) X(edits_take) X(carry) X(carried) X(input_kept) X(input_again) X(command) X(host_command) X(refused) \
    X(opening) X(opening_take) X(local_object) X(local_value) X(local_field) X(read_local_field) X(workers_create) \
    X(workers_frame) X(work) X(work_again) X(work_result) X(work_next) X(work_end) X(work_priority) X(request) \
    X(session_next) X(player_at) X(packet_type) X(hear_packets) X(send_packet) X(packet_next) X(words) X(travel_of) \
    X(travel_keep) X(pause) X(step) X(show) X(match_field) X(match_fixed) X(recording) X(replay) X(replay_end) \
    X(checkpoint_save) X(checkpoint_go) X(checkpoint_save_bytes) X(checkpoint_load_bytes) X(background) X(profile) \
    X(profile_window) X(profile_clear) X(profile_of) X(desync_check) X(correction_smoothing) X(network_supply) \
    X(tick_rate) X(timeout) X(late_join) X(network_says_lost) X(network_reliable) X(network_takes_codes) \
    X(consensus_room) X(consensus_roster) X(consensus_registers) X(consensus_unregistered) X(consensus_registered) \
    X(consensus_refusal) X(network_of) X(network_address) X(network_peer) X(network_failed) X(network_place) \
    X(network_self) X(network_in) X(network_out) X(authenticates) X(proof_wanted) X(prove) X(prove_failed) \
    X(check_next) X(check_answer)
// ...the ones whose name is a word of C's: X(field, name)
#define PURR_EMBED_API_NAMED(X) X(go_on, continue)
// ...and the ones a player's build may lack, NULL there
#define PURR_EMBED_API_OPTIONAL(X) X(console)
// </embed_api>

typedef struct purr_embed_api {
#define PURR_EMBED_API_FIELD(field, name) __typeof__(purr_embed_##name) *field;
#define PURR_EMBED_API_SAME(name) PURR_EMBED_API_FIELD(name, name)
    PURR_EMBED_API(PURR_EMBED_API_SAME)
    PURR_EMBED_API_NAMED(PURR_EMBED_API_FIELD)
    PURR_EMBED_API_OPTIONAL(PURR_EMBED_API_SAME)
#undef PURR_EMBED_API_SAME
#undef PURR_EMBED_API_FIELD
} purr_embed_api;

// The table of a program the host is linked into: `api = (purr_embed_api)PURR_EMBED_LINKED;`
#define PURR_EMBED_LINKED_AS(field, name) .field = purr_embed_##name,
#define PURR_EMBED_LINKED_SAME(name) PURR_EMBED_LINKED_AS(name, name)
#define PURR_EMBED_LINKED                                                                            \
    {                                                                                                \
        PURR_EMBED_API(PURR_EMBED_LINKED_SAME) PURR_EMBED_API_NAMED(PURR_EMBED_LINKED_AS)            \
        PURR_EMBED_API_OPTIONAL(PURR_EMBED_LINKED_SAME)                                              \
    }

// Loads the embed in `folder` (UTF-8): a copy of it, in its folder `loaded`, named for when it was built, so purr can
// write the next while this one runs; a folder a player ships (purr_embed_load_shipped) may not be written, and has it
// loaded where it is. `build`: a sentence that says how this host's game is built, for what is missing. False, with
// sentences in `why` that say what to do, where there is none, it can't be loaded, or another purr's headers made this
// program. It stays loaded for the process's life: the host's state is the process's, and its threads may outlive a game.
bool purr_embed_load(const char *folder, const char *build, purr_embed_api *out, char *why, size_t capacity);

// The game of a folder a player ships, as `purr unity --staged` fills it: `game.dll` (.so, .dylib) beside the embed,
// loaded where it is for the process's life, for purr_embed_desc.game. NULL in a folder purr builds in, whose newest
// game-<n> the embed loads itself (purr_embed_desc.library_dir). `api`: the embed of the same folder, which must be the
// same purr's, as it reads the game's tables the way its own build laid them out. False, with what to do in `why`, for one
// that can't be loaded or isn't
bool purr_embed_load_shipped(const char *folder, const char *build, const purr_embed_api *api, const purr_host_game **game,
                             char *why, size_t capacity);
// ...and its assets, the file `pack`: malloc'd, NULL where the game has none. False where it can't be read
bool purr_embed_read_pack(const char *folder, const char *build, uint8_t **pack, size_t *size, char *why, size_t capacity);

// The same of a library the system finds by its name, with the game in it (`purr unity --android`): `library` is given
// it, for what of the game's it has
bool purr_embed_load_named(const char *name, const char *build, purr_embed_api *out, void **library, char *why, size_t capacity);

// A library at `path` (UTF-8), what it needs looked for beside it: NULL, and the system's words in `why`
void *purr_embed_open_library(const char *path, char *why, size_t capacity);
// NULL where it has none of the name
void (*purr_embed_find(void *library, const char *name))(void);
// When a file was written, for telling one from the next. False where there's no file
bool purr_embed_file_stamp(const char *path, uint64_t *stamp);
