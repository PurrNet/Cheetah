#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Code that never ends, in a development build (purrc --dev): a loop whose condition stays true, a function that goes on
// calling itself, or a handler that spawns or sends what sets it off again. It would stop the whole program, an engine's
// editor with it. So a loop purrc can't tell the end of counts its rounds, and a function that can come back to itself its
// calls. One that goes on for PURR_ENDLESS_SECONDS, takes PURR_ENDLESS_MEMORY more or uses up the thread's stack is said as
// an error with where it is, and left. From then on every such loop and function is left at once, so that the tick comes to
// its end, and the session ends the match (purr_game.endless). A release build has none of it: there, an endless chain of
// events ends the program.

#define PURR_ENDLESS_SECONDS 10
#define PURR_ENDLESS_MEMORY ((uint64_t)2u << 30)

// The two, which a test makes less, to be done sooner
extern uint64_t purr_endless_after_ns, purr_endless_after_bytes;

// How many rounds a loop goes between two looks at the clock: PURR_ENDLESS_ROUNDS, or 1 once something was left
#define PURR_ENDLESS_ROUNDS 65536u
extern uint32_t purr_endless_rounds_now;

// What a loop counts down from as it begins. Then each round: `if (!--left && !(left = purr_endless_round(&since, ...))) break;`
static inline uint32_t purr_endless_rounds(void)
{
    return __atomic_load_n(&purr_endless_rounds_now, __ATOMIC_RELAXED);
}

// Rounds more to go, or 0 to leave the loop. `since` is 0 as the loop begins. `file` NULL for a game with its names
// stripped. A worker's code (purr/worker.h) holds no frame up, so it may go on for as long as it likes.
uint32_t purr_endless_round(uint64_t *since, const char *file, int line);

// As a function that can come back to itself begins: whether to return at once. Any thread
bool purr_endless_call(const char *file, int line);

// The same of the changes a tick or a frame makes, whose handlers make others: rounds more to go, or 0 for none. Then what
// `what` is ("a spawn") and how far down the chain of what made it is said, `when` being "tick" or "frame"
uint32_t purr_endless_commands(uint64_t *since);
void purr_endless_chain_left(const char *what, uint32_t depth, const char *when);

// Why the match can't go on, in a sentence, or NULL: something was left since it was last forgotten
const char *purr_endless_why(bool forget);
