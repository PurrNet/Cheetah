#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/shard.h"

// A sharded world's coordinator:
// from each shard's agent's reports (purr/shard_agent.h), it decides what each
// shard is told (its instructions) and what its host does (actions: start a
// shard, stop one, keep a checkpoint). It carries what shards send each other
// to where it's for, keeps each advertised logical entity's owner,
// sends each region's ghosts to its neighbours, follows the players, splits a
// region whose shard holds too much and merges quiet neighbours, and makes
// checkpoints. It touches no world: what it knows of the shards is what they
// report, so it runs beside them (purr/shards.h) or on another machine.
//
// Each update: the hosts update their shards, hand it each shard's report
// (purr_shard_coordinator_report), then it steps, after which they do its
// actions and hand each shard its instructions. A change of the world's shape
// (a split, a merge) waits for a checkpoint of it to be kept before any shard
// hears of it, so the shards' journals never depend on a shape no checkpoint has.

typedef struct purr_shard_coordinator purr_shard_coordinator;

typedef struct purr_shard_coordinator_desc {
    uint32_t players;  // How many the game takes (purr_game_players)
    double range;      // The game's reach (purr_shard_game.range)
    uint32_t dims;     // ...and how many axes its positions have
    // The box the regions divide, which grow past it to take what goes
    // outside, and regions along each axis to start with (0 counts as 1)
    purr_shard_box world;
    uint32_t split[3];
    // A region whose shard owns more entities than this is split in two, by
    // where they are, down to twice the range across, and two neighbouring
    // regions owning a quarter of it together merge (0: neither)
    uint32_t most_entities;
    // ...and so is one whose shard is steadily busier than this, the share of
    // its time its updates take (purr_shard_agent_busy), and two neighbouring
    // regions merge only if they're a quarter of it together too (0: neither)
    float busiest;
    // Checkpoints: now and then (`checkpoint_seconds`, 0: 60) and after each
    // change of shape. False: none, and a change of shape is told at once.
    bool checkpoints;
    double checkpoint_seconds;
    // What its checkpoints say made them, and what a checkpoint must say to be loaded: the game's simulation
    // identity (purr_game.simulation) and its layout's (purr_game.hash). A checkpoint of another build isn't loaded.
    uint8_t simulation[32];
    uint64_t layout;
    // A new world's own name, for its life (a host's entropy; a loaded world keeps its checkpoint's)
    uint64_t world_id[2];
} purr_shard_coordinator_desc;

// What a checkpoint says of itself, before anything of it is loaded
typedef struct purr_shard_checkpoint_id {
    uint8_t simulation[32]; // The build that made it
    uint64_t layout;
    uint64_t world_id[2];
    uint32_t sequence;      // Counts the world's checkpoints: a journal's records follow the one they name
    bool sealed;            // Made with nothing on its way and nothing owed to the store: no journal goes with it
} purr_shard_checkpoint_id;

typedef enum purr_shard_checkpoint_fit {
    PURR_SHARD_CHECKPOINT_FITS,
    PURR_SHARD_CHECKPOINT_UNREADABLE,  // Not a checkpoint this engine reads
    PURR_SHARD_CHECKPOINT_OTHER_BUILD, // Another simulation's (for a table with none, another layout's)
} purr_shard_checkpoint_fit;

typedef enum purr_shard_action_kind {
    // Start shard `shard`: from `world` (its packed world, a checkpoint's) and
    // its journal's records from tick `tick` on; or, with no world, a world
    // started anew from `config` (its CONFIG message) at tick `tick`, the
    // root's in the game's start scene. Then its agent, with `ticks_before`
    // the tick it goes on from, and fresh when it went on from a checkpoint.
    PURR_SHARD_ACTION_START,
    // Stop shard `shard`: its region merged into another's, and it's empty.
    PURR_SHARD_ACTION_STOP,
    // Keep this checkpoint (`data`, `size`) for good, then say so
    // (purr_shard_coordinator_kept): the journals' records before it aren't needed.
    PURR_SHARD_ACTION_CHECKPOINT,
} purr_shard_action_kind;

typedef struct purr_shard_action {
    purr_shard_action_kind kind;
    uint32_t shard;
    uint32_t tick;
    const uint8_t *config;
    uint32_t config_size;
    const uint8_t *world;
    uint32_t world_size;
    const uint8_t *data;
    uint32_t size;
} purr_shard_action;

// A new world: its first actions start the root and the regions.
purr_shard_coordinator *purr_shard_coordinator_create(const purr_shard_coordinator_desc *desc, double now);
// A world from a checkpoint (PURR_SHARD_ACTION_CHECKPOINT's bytes): its first
// actions start each shard from its world. NULL for bytes that aren't one.
purr_shard_coordinator *purr_shard_coordinator_load(const purr_shard_coordinator_desc *desc, const uint8_t *data,
                                                    uint32_t size, double now);
void purr_shard_coordinator_destroy(purr_shard_coordinator *c);

// A shard's report: false for bytes that aren't one, or a shard it doesn't run.
bool purr_shard_coordinator_report(purr_shard_coordinator *c, const uint8_t *report, uint32_t size);
// Decides, from the reports since the last step.
void purr_shard_coordinator_step(purr_shard_coordinator *c, double now);
// Its actions since the last step, in order, for the host: valid until the
// next step. How many there are.
uint32_t purr_shard_coordinator_actions(const purr_shard_coordinator *c, const purr_shard_action **out);
// A shard's instructions, for its agent (purr_shard_agent_apply): bytes to
// free(), or NULL when there are none.
uint8_t *purr_shard_coordinator_instructions(purr_shard_coordinator *c, uint32_t shard, uint32_t *size);
// The last checkpoint is kept for good.
void purr_shard_coordinator_kept(purr_shard_coordinator *c);
// A shard started again, elsewhere, from the last checkpoint and its journal
// (its host failed): what it was handed and hadn't applied went with it, so
// every shard sends again what wasn't acknowledged (receivers drop what they
// had by number), it's told the regions and the players again, its
// neighbours send it their ghosts whole, and its first report says what it
// owns and holds.
void purr_shard_coordinator_restarted(purr_shard_coordinator *c, uint32_t shard);
// Whether it waits for shards' checkpoints (their next reports have them).
bool purr_shard_coordinator_checkpointing(const purr_shard_coordinator *c);
// The game's build changed and its worlds were laid out anew: checkpoints of
// the old layout are no use to it, so one is made as soon as it can be.
void purr_shard_coordinator_rebuilt(purr_shard_coordinator *c);

// A checkpoint's identity: false for bytes that aren't one.
bool purr_shard_checkpoint_identity(const uint8_t *data, uint32_t size, purr_shard_checkpoint_id *out);
// Whether a build with this simulation identity and layout goes on from it: the same simulation, or where
// both have none (handwritten game tables), the same layout, as a player's admission is decided.
purr_shard_checkpoint_fit purr_shard_checkpoint_fits(const uint8_t *data, uint32_t size, const uint8_t simulation[32],
                                                     uint64_t layout);
// Marks a checkpoint sealed, in place: its maker's to say (purr_shards_seal). False for bytes that aren't one.
bool purr_shard_checkpoint_seal(uint8_t *data, uint32_t size);
// The coordinator's build changed in place (a hot reload): its later checkpoints are the new one's.
void purr_shard_coordinator_identity(purr_shard_coordinator *c, const uint8_t simulation[32], uint64_t layout);
// The world's name and the last checkpoint's number.
void purr_shard_coordinator_world(const purr_shard_coordinator *c, uint64_t world_id[2], uint32_t *sequence);

// One shard's world in a checkpoint (PURR_SHARD_ACTION_CHECKPOINT's bytes),
// and the tick its journal goes on from: false for none, or bytes that aren't one.
bool purr_shard_checkpoint_world(const uint8_t *data, uint32_t size, uint32_t shard, const uint8_t **world,
                                 uint32_t *world_size, uint32_t *tick);
// A checkpoint with each shard's world made anew by `world` (from its packed
// bytes, as bytes to free(), or NULL to fail): a hot reload's, carried over
// to another layout. NULL for bytes that aren't a checkpoint, or a world that fails.
// With no `world`, each stays as it is. With `simulation`, the checkpoint is that build's from then on (its
// simulation identity and `layout`), unsealed: the one way a checkpoint crosses builds.
typedef uint8_t *(*purr_shard_rewrite_fn)(void *user, uint32_t shard, const uint8_t *world, uint32_t size, uint32_t *out_size);
uint8_t *purr_shard_checkpoint_rewrite(const uint8_t *data, uint32_t size, purr_shard_rewrite_fn world, void *user,
                                       const uint8_t *simulation, uint64_t layout, uint32_t *out_size);

// A checkpoint now, its own part and each running shard's world as `world`
// gives it (packed, with the tick its journal goes on from): for a host with
// every shard at hand (purr_shards_save). Bytes to free().
typedef uint8_t *(*purr_shard_world_fn)(void *user, uint32_t shard, uint32_t *size, uint32_t *tick);
uint8_t *purr_shard_coordinator_save(purr_shard_coordinator *c, purr_shard_world_fn world, void *user, uint32_t *size);
// The host kept the last checkpoint purr_shard_coordinator_save made, for good, between steps: the world as it
// starts or goes on needs no checkpoint of the coordinator's own, which is due at its next change or a period on.
// Nothing while one of its own is under way, or a change waits for one.
void purr_shard_coordinator_saved(purr_shard_coordinator *c);

// A player joined the world, or left it: the root sends PlayerJoined or PlayerLeft.
void purr_shard_coordinator_player(purr_shard_coordinator *c, purr_player_id player, bool joined);
// Shards are numbered from 0, the root; one that ended is no shard.
uint32_t purr_shard_coordinator_count(const purr_shard_coordinator *c);
bool purr_shard_coordinator_running(const purr_shard_coordinator *c, uint32_t shard);
bool purr_shard_coordinator_region(const purr_shard_coordinator *c, uint32_t shard, purr_shard_box *out); // False for the root
// A shard's status, as it last reported it.
void purr_shard_coordinator_status(const purr_shard_coordinator *c, uint32_t shard, purr_shard_status *out);
// Which shard owns an entity, as far as it knows: -1 for none.
int32_t purr_shard_coordinator_owner(const purr_shard_coordinator *c, purr_entity e);
// The shard whose region holds a position, or the root's (0) outside them all.
uint32_t purr_shard_coordinator_at(const purr_shard_coordinator *c, const double p[3]);
// The match a shard's host knows it by, for players' routes (0 in one process).
void purr_shard_coordinator_set_match(purr_shard_coordinator *c, uint32_t shard, uint64_t match);
