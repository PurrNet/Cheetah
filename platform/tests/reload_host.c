#include "purr/host.h"

#ifdef PURR_RELOAD_PLAIN
const purr_host_game *purr_host_library(void);
#endif

int main(int argc, char **argv)
{
#ifdef PURR_RELOAD_PLAIN
    purr_host_run(&(purr_run_desc){.argc = argc, .argv = argv}, purr_host_library());
#else
    if (argc < 2) return 2;
    // Which purr built this host, where the test says one: libraries another built aren't loaded
    purr_host_run_library(&(purr_run_desc){.argc = argc - 1, .argv = argv + 1, .made_by = getenv("PURR_RELOAD_MADE_BY")},
                          argv[1]);
#endif
}
