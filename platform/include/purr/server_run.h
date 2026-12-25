#pragma once

// Include after the generated game header. Optional process entry supplied by
// game C: void purr_server_entry(purr_hosting_desc *host).
#include "purr/serve.h"

#ifdef __APPLE__
// Supply a replaceable default so standalone Mach-O servers link without a hook.
__attribute__((weak)) void purr_server_entry(purr_hosting_desc *host)
{
    (void)host;
}
#else
extern void purr_server_entry(purr_hosting_desc *host) __attribute__((weak));
#endif

#ifdef PURR_SERVER_CONSOLE
// Keep the game's lifecycle hooks and leave the entire stdin reader out of normal server links.
void purr_server_console(purr_hosting_desc *host);
static void purr_dev_server_entry(purr_hosting_desc *host)
{
#ifdef __APPLE__
    purr_server_entry(host);
#else
    if (purr_server_entry) purr_server_entry(host);
#endif
    purr_server_console(host);
}
#endif

static inline int purr_server_run(const int argc, char **argv, const char *name)
{
    const purr_serve_desc desc = {.argc = argc, .argv = argv, .game = &purr_game_api, .pack_name = name,
#ifdef PURR_SERVER_TICK_RATE // purr build --server --tick-rate
        .tick_rate = PURR_SERVER_TICK_RATE,
#endif
#ifdef PURR_SERVER_TIMEOUT // purr build --server --timeout
        .timeout = PURR_SERVER_TIMEOUT,
#endif
#ifdef PURR_MAIN_IS_LOCAL
        .main_is_local = true,
#endif
#if defined(PURR_HAS_ASSETS) && (!defined(PURR_SERVER_BUILD) || PURR_SERVER_HAS_ASSETS)
        .assets = purr_assets_load,
#endif
#ifdef PURR_SERVER_CONSOLE
        .entry = purr_dev_server_entry};
#else
        .entry = purr_server_entry};
#endif
    return purr_serve(&desc);
}
