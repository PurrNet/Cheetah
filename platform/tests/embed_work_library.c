// A build of embed_work_reload.purr as purr writes one for an editor's embed to load (compiler/cli/build.c's library.c)

#include "game.h"
#include "purr/run.h"

extern const purr_layout purr_game_layout;

PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)
{
    static purr_host_game game;
    game = purr_host_game_api;
    game.layout = &purr_game_layout;
    return &game;
}

PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)
{
    return PURR_HOST_SHAPE;
}

PURR_HOST_EXPORT const char *purr_host_library_made_by(void)
{
    return "test";
}
