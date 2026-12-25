#pragma once

#include "game.h"

typedef struct cr_presentation cr_presentation;

// Each machine owns its local state and consumes its own event log. UINT32_MAX is an observer.
cr_presentation *cr_presentation_create(uint32_t slot);
void cr_presentation_destroy(cr_presentation *p);
purr_event_log *cr_presentation_events(cr_presentation *p);
purr_local *cr_presentation_local(cr_presentation *p);

// A new live session attaches to the same local handlers after silent catch-up.
bool cr_present_attach(cr_presentation *p, const purr_world *world);

// Pass the settled endpoints in order. Only snapshots already recycled by the
// prediction ring may be NULL. The last endpoint must always be present.
bool cr_present_client(cr_presentation *p, purr_view_worlds view, const purr_world *const *applied,
                       uint32_t count, uint32_t settled);
// A live recovery client advances one tick. A recovered snapshot can jump straight to any boundary.
bool cr_present_settled(cr_presentation *p, const purr_world *world, bool live);
