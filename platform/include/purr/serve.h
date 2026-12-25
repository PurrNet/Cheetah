#pragma once

#include "purr/hosting.h"

typedef struct purr_serve_desc {
    int argc;
    char **argv;
    const purr_game *game;
    const char *pack_name; // Basename beside the executable, without .pack.
    bool main_is_local;
    uint32_t tick_rate; // Ticks a second its matches run at, unless --tick-rate says; 0 for the game's
    uint32_t timeout;   // Seconds of silence before a player is dropped, unless --timeout says; 0 for the game's
    bool (*assets)(const uint8_t *bytes, size_t size);
    // Process entry point: configure policy/authentication and the per-match
    // start callback here. Host defaults and command-line limits are supplied.
    void (*entry)(purr_hosting_desc *host);
} purr_serve_desc;

// Real-time headless service; no window, graphics context, audio or local state.
// Returns on SIGINT/SIGTERM or --frames. Desktop only.
int purr_serve(const purr_serve_desc *desc);
