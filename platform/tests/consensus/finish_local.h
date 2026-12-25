#pragma once

#include "game.h"

bool cr_show_win(const purr_world *world, purr_event_log *events, uint32_t slot);
#ifdef PURR_LOCAL_CONSENSUS
int cr_finish_local(int argc, char **argv);
#endif
