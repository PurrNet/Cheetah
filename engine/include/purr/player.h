#pragma once

#include <stdbool.h>
#include <stdint.h>

// Player identity (Purr's PlayerID).
//
// The simulation only ever sees player IDs, never connections: the networking
// layer maps connections to IDs, so a player who reconnects and gets their ID
// back keeps everything they owned.
//
// A zeroed ID is "no player". PlayerID(n) in Purr is stored as n + 1.

// How many players a match takes is the game's: its `maxPlayers` setting
// (purr_game.max_players), PURR_PLAYERS_DEFAULT without one, and at most
// PURR_PLAYERS_MOST.
#define PURR_PLAYERS_DEFAULT 16u
#define PURR_PLAYERS_MOST 65536u

// How a player who joins a Consensus match that's under way gets its world, its
// `lateJoiners` and `lateJoinLimit` settings (purr_game.late_join). Every machine goes by its own. One that runs
// every tick since the start itself takes nobody's word for the world. The number is the seconds that may take before a
// copy of one player's will do (a world two players or more agree on always does), or:
#define PURR_LATE_JOIN_ALWAYS (-1) // It runs them however long that takes, and takes nobody's copy
#define PURR_LATE_JOIN_NEVER (-2)  // It takes one player's copy right away
#define PURR_LATE_JOIN_DEFAULT 20
#define PURR_LATE_JOIN_MOST 3600

typedef struct purr_player_id {
    uint32_t id; // 0 = no player, otherwise player index + 1
} purr_player_id;

static inline purr_player_id purr_player_from_index(const int32_t index)
{
    return (purr_player_id){index >= 0 ? (uint32_t)index + 1u : 0u};
}

static inline bool purr_player_is_null(const purr_player_id p)
{
    return p.id == 0;
}

static inline bool purr_player_equal(const purr_player_id a, const purr_player_id b)
{
    return a.id == b.id;
}

// Index into per-player arrays, or -1 for no player or an ID no game takes. A
// game takes fewer than the most: code that indexes its arrays checks its own
// count too (PURR_GAME_PLAYERS in generated code).
static inline int32_t purr_player_index(const purr_player_id p)
{
    return p.id >= 1 && p.id <= PURR_PLAYERS_MOST ? (int32_t)(p.id - 1u) : -1;
}

// A set of players, a bit each by index, with room for one slot past the last
// player's: the server's input comes after the players' (see purr/session.h).
#define PURR_PLAYER_SET_BITS ((PURR_PLAYERS_MOST + 64u) / 64u * 64u)
typedef struct purr_player_set {
    uint64_t bits[PURR_PLAYER_SET_BITS / 64u];
    uint32_t words; // Nonzero prefix, maintained by add/remove; zero initialization is empty.
} purr_player_set;

static inline bool purr_players_has(const purr_player_set *s, const uint32_t i)
{
    return i < PURR_PLAYER_SET_BITS && (i >> 6) < s->words && (s->bits[i >> 6] >> (i & 63u) & 1u) != 0;
}

static inline void purr_players_add(purr_player_set *s, const uint32_t i)
{
    if (i < PURR_PLAYER_SET_BITS) {
        s->bits[i >> 6] |= 1ull << (i & 63u);
        if (s->words <= (i >> 6)) s->words = (i >> 6) + 1u;
    }
}

static inline void purr_players_remove(purr_player_set *s, const uint32_t i)
{
    if (i < PURR_PLAYER_SET_BITS) {
        s->bits[i >> 6] &= ~(1ull << (i & 63u));
        while (s->words && !s->bits[s->words - 1u]) s->words--;
    }
}

// ...and those in `more`
static inline void purr_players_union(purr_player_set *s, const purr_player_set *more)
{
    for (uint32_t i = 0; i < more->words; i++) s->bits[i] |= more->bits[i];
    if (s->words < more->words) s->words = more->words;
}

static inline bool purr_players_any(const purr_player_set *s)
{
    return s->words != 0;
}
