#pragma once

#include "purr/session.h"

typedef struct purr_preparation purr_preparation;

// Runs preparation on an independent world. Updates and views retain their
// current endpoint until the completed world is acquired on the calling thread.
bool purr_preparation_update(purr_preparation **state, const purr_game *game,
                             void *world, const purr_jobs *jobs, purr_event_log *events);
bool purr_preparation_update_clients(purr_preparation **state, const purr_game *game,
                                     void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *events);
// The server's: the same, and what preparation asks of the match's store goes into `store` with the world it made,
// after what's there (the requests of the ticks before, which come first)
struct purr_storage;
bool purr_preparation_update_server(purr_preparation **state, const purr_game *game, void *world, const purr_jobs *jobs,
                                    purr_event_log *per_player, purr_event_log *events, struct purr_storage *store);
void purr_preparation_free(purr_preparation *state);
// The calculation itself, by the copy of the engine the game's code runs on (purr/engine.h), on the thread `worker`
// (purr_worker_current) has it on: preparation's own.
void purr_preparation_run(purr_preparation *preparation, const void *worker);
// Compiler safe points publish completed preparation statements for local views.
// The published endpoint is observational only and never drives match ticks.
void purr_preparation_publish(void *world);
const void *purr_preparation_view(const purr_preparation *state);
