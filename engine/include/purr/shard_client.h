#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/session.h"
#include "purr/shard.h"

// A player's machine in a sharded match (purr/shards.h): a client of each
// shard its route says it follows (purr_shard_game.route), all as the same
// player, its input going to each. One of them is its home, the shard that
// owns most of its player's entities: the world it plays in and views draw.
// Following the shards near its player's entities, it moves its home to one
// of them as its entities do, with nothing to download. It follows the shards
// owning an area it's asked to watch too (Session.Watch), and views draw
// what each shard it follows owns.

typedef struct purr_shard_client purr_shard_client;

typedef struct purr_shard_client_desc {
    // How each of its clients is made. Its transport and server are the first
    // shard's, the root's: the world's front door, which gives this machine
    // its player and cookie.
    purr_client_desc client;
    // Where another shard's server is, to follow it: false while it can't be
    // reached yet (asked again each update). `match` is what its host knows
    // it by. NULL: only the first shard is ever followed.
    bool (*reach)(void *user, uint32_t shard, uint64_t match, purr_transport *transport, purr_address *server);
    void *user;
} purr_shard_client_desc;

purr_shard_client *purr_shard_client_create(const purr_shard_client_desc *desc, double now);
void purr_shard_client_destroy(purr_shard_client *c);
void purr_shard_client_update(purr_shard_client *c, double now);

// The client of its home shard, and which shard that is.
purr_client *purr_shard_client_home(const purr_shard_client *c);
// purr_client_desc.timeout, of every shard's client from now on
void purr_shard_client_set_timeout(purr_shard_client *c, uint32_t seconds);
uint32_t purr_shard_client_home_shard(const purr_shard_client *c);
// The game's build changed (a hot reload): the clients it makes from now on
// are `game`'s. Those it has, the caller carries over (purr_session_migrate).
void purr_shard_client_rebuilt(purr_shard_client *c, const purr_game *game);
// Shards numbered below this can have a client (purr_shard_client_session).
uint32_t purr_shard_client_room(const purr_shard_client *c);
// The client of a shard it follows, or NULL.
purr_client *purr_shard_client_session(const purr_shard_client *c, uint32_t shard);
// How many times its home moved to another shard, and how many clients of
// shards it made, the first's included.
uint32_t purr_shard_client_moves(const purr_shard_client *c);
uint32_t purr_shard_client_joins(const purr_shard_client *c);
// Adds the bytes its clients sent and received over networks so far, those of shards it left included.
void purr_shard_client_add_traffic(const purr_shard_client *c, uint64_t *sent, uint64_t *received);
// An area to watch, wherever its player is: it follows every shard whose
// region is within the game's reach of it, as well as those its route names.
// NULL: only its route's.
void purr_shard_client_watch(purr_shard_client *c, const purr_shard_box *area);
// What views draw beside its home's world: each other shard it follows that
// it plays in, as purr_client_view has it, and which shard that is. Up to
// `capacity`, and how many there are.
uint32_t purr_shard_client_views(const purr_shard_client *c, purr_view_worlds *out, uint32_t *shards, uint32_t capacity);
// After drawing them, each one's purr_client_mark_presented.
void purr_shard_client_mark_presented(purr_shard_client *c);
